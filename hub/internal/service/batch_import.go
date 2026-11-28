package service

import (
	"archive/zip"
	"bytes"
	"context"
	"encoding/csv"
	"errors"
	"fmt"
	"io"
	"path"
	"strings"

	"github.com/google/uuid"
)

type BatchImportRowResult struct {
	Row        int        `json:"row"`
	PersonNo   string     `json:"person_no"`
	Name       string     `json:"name"`
	Status     string     `json:"status"`
	Error      string     `json:"error,omitempty"`
	PersonUUID *uuid.UUID `json:"person_uuid,omitempty"`
}

type BatchImportResult struct {
	Total     int                    `json:"total"`
	Succeeded int                    `json:"succeeded"`
	Failed    int                    `json:"failed"`
	Results   []BatchImportRowResult `json:"results"`
}

func isImageExt(name string) bool {
	ext := strings.ToLower(path.Ext(name))
	return ext == ".jpg" || ext == ".jpeg" || ext == ".png" || ext == ".bmp" || ext == ".webp"
}

func readZipEntryLimited(f *zip.File, maxBytes int64) ([]byte, error) {
	if f.UncompressedSize64 > uint64(maxBytes) {
		return nil, fmt.Errorf("entry %s exceeds size limit", f.Name)
	}
	rc, err := f.Open()
	if err != nil {
		return nil, err
	}
	defer rc.Close()
	data, err := io.ReadAll(io.LimitReader(rc, maxBytes+1))
	if err != nil {
		return nil, err
	}
	if int64(len(data)) > maxBytes {
		return nil, fmt.Errorf("entry %s exceeds size limit", f.Name)
	}
	return data, nil
}

func normalizeHeader(h string) string {
	s := strings.TrimSpace(strings.TrimPrefix(h, "\uFEFF"))
	s = strings.ToLower(s)
	switch s {
	case "person_no", "学号", "工号", "学/工号":
		return "person_no"
	case "name", "姓名":
		return "name"
	case "gender", "性别":
		return "gender"
	case "person_type", "身份", "人员身份", "类型":
		return "person_type"
	case "department", "学院", "部门", "学院/部门":
		return "department"
	case "building_code", "楼栋编码", "楼栋":
		return "building_code"
	case "room_no", "宿舍号", "房间号":
		return "room_no"
	case "phone_masked", "手机号", "电话":
		return "phone_masked"
	case "photo", "照片", "photo_file", "照片文件":
		return "photo"
	case "group_name", "权限组":
		return "group_name"
	default:
		return s
	}
}

func normalizeGender(v string) string {
	switch strings.ToUpper(strings.TrimSpace(v)) {
	case "M", "男", "MALE":
		return "M"
	case "F", "女", "FEMALE":
		return "F"
	default:
		return "U"
	}
}

func normalizePersonType(v string) string {
	switch strings.ToUpper(strings.TrimSpace(v)) {
	case "DORM_STAFF", "宿管":
		return "DORM_STAFF"
	case "MAINTENANCE", "维修", "保洁":
		return "MAINTENANCE"
	case "VISITOR", "访客":
		return "VISITOR"
	default:
		return "STUDENT"
	}
}

func (s *PersonService) BatchImportFromZip(
	ctx context.Context,
	zipBytes []byte,
	defaultBuildingID *uuid.UUID,
	defaultGroupID *uuid.UUID,
) (*BatchImportResult, error) {
	zr, err := zip.NewReader(bytes.NewReader(zipBytes), int64(len(zipBytes)))
	if err != nil {
		return nil, fmt.Errorf("invalid zip archive: %w", err)
	}
	if len(zr.File) > 2000 {
		return nil, errors.New("zip contains too many entries")
	}

	var csvData []byte
	var csvName string
	photosByRel := make(map[string][]byte)
	photosByBase := make(map[string][]byte)
	photosByStem := make(map[string][]byte)
	photoNameByKey := make(map[string]string)

	for _, f := range zr.File {
		if f.FileInfo().IsDir() {
			continue
		}
		norm := strings.TrimPrefix(path.Clean("/"+strings.ReplaceAll(f.Name, "\\", "/")), "/")
		if strings.HasPrefix(norm, "__MACOSX/") || strings.HasPrefix(path.Base(norm), "._") {
			continue
		}
		lower := strings.ToLower(norm)
		if strings.HasSuffix(lower, ".csv") {
			if csvData == nil || strings.EqualFold(path.Base(norm), "persons.csv") || strings.EqualFold(path.Base(norm), "students.csv") {
				data, err := readZipEntryLimited(f, 5*1024*1024)
				if err != nil {
					return nil, err
				}
				csvData = data
				csvName = norm
			}
			continue
		}
		if isImageExt(norm) {
			data, err := readZipEntryLimited(f, 15*1024*1024)
			if err != nil {
				return nil, err
			}
			baseLower := strings.ToLower(path.Base(norm))
			stemLower := strings.TrimSuffix(baseLower, path.Ext(baseLower))
			photosByRel[lower] = data
			photosByBase[baseLower] = data
			photosByStem[stemLower] = data
			photoNameByKey[lower] = path.Base(norm)
			photoNameByKey[baseLower] = path.Base(norm)
			photoNameByKey[stemLower] = path.Base(norm)
		}
	}

	if len(csvData) == 0 {
		return nil, errors.New("csv file not found inside zip archive")
	}
	csvData = bytes.TrimPrefix(csvData, []byte{0xEF, 0xBB, 0xBF})

	cr := csv.NewReader(bytes.NewReader(csvData))
	cr.TrimLeadingSpace = true
	cr.FieldsPerRecord = -1
	records, err := cr.ReadAll()
	if err != nil {
		return nil, fmt.Errorf("parse %s: %w", csvName, err)
	}
	if len(records) < 2 {
		return nil, errors.New("csv contains no data rows")
	}

	colIndex := make(map[string]int)
	for i, h := range records[0] {
		key := normalizeHeader(h)
		if key != "" {
			colIndex[key] = i
		}
	}
	if _, ok := colIndex["person_no"]; !ok {
		return nil, errors.New("csv missing required column: person_no")
	}
	if _, ok := colIndex["name"]; !ok {
		return nil, errors.New("csv missing required column: name")
	}

	bldgByKey := make(map[string]uuid.UUID)
	if rows, err := s.pool.Query(ctx, `SELECT id, code, name FROM buildings`); err == nil {
		for rows.Next() {
			var id uuid.UUID
			var code, name string
			if rows.Scan(&id, &code, &name) == nil {
				bldgByKey[strings.ToLower(strings.TrimSpace(code))] = id
				bldgByKey[strings.ToLower(strings.TrimSpace(name))] = id
			}
		}
		rows.Close()
	}

	groupByName := make(map[string]uuid.UUID)
	if rows, err := s.pool.Query(ctx, `SELECT group_id, name FROM access_groups`); err == nil {
		for rows.Next() {
			var id uuid.UUID
			var name string
			if rows.Scan(&id, &name) == nil {
				groupByName[strings.ToLower(strings.TrimSpace(name))] = id
			}
		}
		rows.Close()
	}

	getCol := func(row []string, key string) string {
		idx, ok := colIndex[key]
		if !ok || idx < 0 || idx >= len(row) {
			return ""
		}
		return strings.TrimSpace(row[idx])
	}

	res := &BatchImportResult{
		Results: make([]BatchImportRowResult, 0, len(records)-1),
	}

	for rIdx := 1; rIdx < len(records); rIdx++ {
		row := records[rIdx]
		personNo := getCol(row, "person_no")
		name := getCol(row, "name")
		if personNo == "" && name == "" {
			continue
		}
		res.Total++

		rowRes := BatchImportRowResult{
			Row:      rIdx + 1,
			PersonNo: personNo,
			Name:     name,
		}
		if personNo == "" || name == "" {
			rowRes.Status = "error"
			rowRes.Error = "缺少学/工号或姓名"
			res.Failed++
			res.Results = append(res.Results, rowRes)
			continue
		}

		photoRef := strings.ToLower(strings.TrimPrefix(strings.ReplaceAll(getCol(row, "photo"), "\\", "/"), "/"))
		var photoBytes []byte
		var photoName string
		if photoRef != "" {
			if b, ok := photosByRel[photoRef]; ok {
				photoBytes = b
				photoName = photoNameByKey[photoRef]
			} else if b, ok := photosByBase[path.Base(photoRef)]; ok {
				photoBytes = b
				photoName = photoNameByKey[path.Base(photoRef)]
			}
		}
		if len(photoBytes) == 0 {
			stem := strings.ToLower(personNo)
			if b, ok := photosByStem[stem]; ok {
				photoBytes = b
				photoName = photoNameByKey[stem]
			}
		}
		if len(photoBytes) == 0 {
			rowRes.Status = "error"
			rowRes.Error = "未在 ZIP 中找到对应人像照片"
			res.Failed++
			res.Results = append(res.Results, rowRes)
			continue
		}

		bldgID := defaultBuildingID
		if bKey := strings.ToLower(getCol(row, "building_code")); bKey != "" {
			if id, ok := bldgByKey[bKey]; ok {
				idCopy := id
				bldgID = &idCopy
			} else {
				rowRes.Status = "error"
				rowRes.Error = fmt.Sprintf("未找到楼栋: %s", getCol(row, "building_code"))
				res.Failed++
				res.Results = append(res.Results, rowRes)
				continue
			}
		}

		groupID := defaultGroupID
		if gKey := strings.ToLower(getCol(row, "group_name")); gKey != "" {
			if id, ok := groupByName[gKey]; ok {
				idCopy := id
				groupID = &idCopy
			} else {
				rowRes.Status = "error"
				rowRes.Error = fmt.Sprintf("未找到权限组: %s", getCol(row, "group_name"))
				res.Failed++
				res.Results = append(res.Results, rowRes)
				continue
			}
		}

		p, err := s.EnrollPerson(ctx, EnrollInput{
			PersonNo:       personNo,
			Name:           name,
			Gender:         normalizeGender(getCol(row, "gender")),
			PhoneMasked:    getCol(row, "phone_masked"),
			Department:     getCol(row, "department"),
			PersonType:     normalizePersonType(getCol(row, "person_type")),
			HomeBuildingID: bldgID,
			RoomNo:         getCol(row, "room_no"),
			GroupID:        groupID,
			PhotoFilename:  photoName,
			PhotoBytes:     photoBytes,
		})
		if err != nil {
			rowRes.Status = "error"
			rowRes.Error = err.Error()
			res.Failed++
			res.Results = append(res.Results, rowRes)
			continue
		}

		rowRes.Status = "ok"
		idCopy := p.PersonUUID
		rowRes.PersonUUID = &idCopy
		res.Succeeded++
		res.Results = append(res.Results, rowRes)
	}

	return res, nil
}
