package service

import (
	"bytes"
	"context"
	"encoding/csv"
	"encoding/json"
	"fmt"
	"strconv"
	"strings"
	"time"

	"facesentinel/hub/internal/mqtt"

	"github.com/google/uuid"
)

type CurfewPolicy struct {
	Enabled         bool   `json:"enabled"`
	CurfewTime      string `json:"curfew_time"`
	MorningTime     string `json:"morning_time"`
	BlockExit       bool   `json:"block_exit"`
	AbsentThreshold int    `json:"absent_threshold"`
}

func DefaultCurfewPolicy() CurfewPolicy {
	return CurfewPolicy{
		Enabled:         true,
		CurfewTime:      "23:00",
		MorningTime:     "05:30",
		BlockExit:       false,
		AbsentThreshold: 2,
	}
}

func normalizeCurfewPolicy(in CurfewPolicy) CurfewPolicy {
	_, curfewStr := parseClockMinutes(in.CurfewTime, 23, 0)
	_, morningStr := parseClockMinutes(in.MorningTime, 5, 30)
	absent := in.AbsentThreshold
	if absent < 1 || absent > 30 {
		absent = 2
	}
	return CurfewPolicy{
		Enabled:         in.Enabled,
		CurfewTime:      curfewStr,
		MorningTime:     morningStr,
		BlockExit:       in.BlockExit,
		AbsentThreshold: absent,
	}
}

type CurfewQuery struct {
	CurfewTime   string
	MorningTime  string
	AbsentDays   int
	LookbackDays int
	BuildingID   *uuid.UUID
}

type LateReturnItem struct {
	LogUUID      uuid.UUID  `json:"log_uuid"`
	PersonUUID   uuid.UUID  `json:"person_uuid"`
	PersonNo     string     `json:"person_no"`
	PersonName   string     `json:"person_name"`
	BuildingName string     `json:"building_name"`
	RoomNo       string     `json:"room_no"`
	DeviceCode   string     `json:"device_code"`
	Direction    string     `json:"direction"`
	OccurredAt   time.Time  `json:"occurred_at"`
	LocalTimeStr string     `json:"local_time_str"`
	LateMinutes  int        `json:"late_minutes"`
	BuildingID   *uuid.UUID `json:"building_id,omitempty"`
}

type ConsecutiveAbsentItem struct {
	PersonUUID   uuid.UUID  `json:"person_uuid"`
	PersonNo     string     `json:"person_no"`
	PersonName   string     `json:"person_name"`
	BuildingName string     `json:"building_name"`
	RoomNo       string     `json:"room_no"`
	DormState    string     `json:"dorm_state"`
	LastInAt     *time.Time `json:"last_in_at,omitempty"`
	LastOutAt    *time.Time `json:"last_out_at,omitempty"`
	AbsentDays   int        `json:"absent_days"`
	Severity     string     `json:"severity"`
}

type CurfewStatsResponse struct {
	CurfewTime        string                  `json:"curfew_time"`
	MorningTime       string                  `json:"morning_time"`
	AbsentThreshold   int                     `json:"absent_threshold"`
	LookbackDays      int                     `json:"lookback_days"`
	AnalyzedStudents  int                     `json:"analyzed_students"`
	LateCount         int                     `json:"late_count"`
	AbsentCount       int                     `json:"absent_count"`
	OutsideNowCount   int                     `json:"outside_now_count"`
	LateReturns       []LateReturnItem        `json:"late_returns"`
	ConsecutiveAbsent []ConsecutiveAbsentItem `json:"consecutive_absent"`
}

func parseClockMinutes(hhmm string, fallbackHour, fallbackMin int) (int, string) {
	parts := strings.Split(strings.TrimSpace(hhmm), ":")
	if len(parts) == 2 {
		h, err1 := strconv.Atoi(parts[0])
		m, err2 := strconv.Atoi(parts[1])
		if err1 == nil && err2 == nil && h >= 0 && h <= 23 && m >= 0 && m <= 59 {
			return h*60 + m, fmt.Sprintf("%02d:%02d", h, m)
		}
	}
	return fallbackHour*60 + fallbackMin, fmt.Sprintf("%02d:%02d", fallbackHour, fallbackMin)
}

func loadLocalZone() *time.Location {
	if loc, err := time.LoadLocation("Asia/Shanghai"); err == nil {
		return loc
	}
	return time.FixedZone("CST", 8*3600)
}

func (s *AuditService) GetCurfewStats(ctx context.Context, q CurfewQuery) (*CurfewStatsResponse, error) {
	curfewMin, curfewStr := parseClockMinutes(q.CurfewTime, 23, 0)
	morningMin, morningStr := parseClockMinutes(q.MorningTime, 5, 30)
	if q.AbsentDays < 1 || q.AbsentDays > 30 {
		q.AbsentDays = 2
	}
	if q.LookbackDays < 1 || q.LookbackDays > 30 {
		q.LookbackDays = 7
	}

	loc := loadLocalZone()
	now := time.Now().In(loc)
	since := now.Add(-time.Duration(q.LookbackDays) * 24 * time.Hour)

	lateQuery := `
		SELECT l.log_uuid, l.person_uuid, COALESCE(p.person_no, ''), COALESCE(p.name, l.person_name_snap),
		       b.name, COALESCE(p.room_no, ''), d.device_code, l.direction, l.occurred_at, d.building_id
		FROM access_logs l
		INNER JOIN devices d ON d.device_id = l.device_id
		INNER JOIN buildings b ON b.id = d.building_id
		LEFT JOIN persons p ON p.person_uuid = l.person_uuid
		WHERE l.event_type IN ('PASS', 'LATE_RETURN')
		  AND l.person_uuid IS NOT NULL
		  AND l.direction IN ('IN', 'BOTH')
		  AND l.occurred_at >= $1`
	args := []any{since}
	if q.BuildingID != nil {
		lateQuery += ` AND d.building_id = $2`
		args = append(args, *q.BuildingID)
	}
	lateQuery += ` ORDER BY l.occurred_at DESC LIMIT 300`

	rows, err := s.pool.Query(ctx, lateQuery, args...)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	lateList := make([]LateReturnItem, 0)
	for rows.Next() {
		var item LateReturnItem
		if err := rows.Scan(
			&item.LogUUID, &item.PersonUUID, &item.PersonNo, &item.PersonName,
			&item.BuildingName, &item.RoomNo, &item.DeviceCode, &item.Direction,
			&item.OccurredAt, &item.BuildingID,
		); err != nil {
			return nil, err
		}
		lt := item.OccurredAt.In(loc)
		minOfDay := lt.Hour()*60 + lt.Minute()
		isLate := false
		if curfewMin > morningMin {
			isLate = minOfDay >= curfewMin || minOfDay < morningMin
		} else if curfewMin < morningMin {
			isLate = minOfDay >= curfewMin && minOfDay < morningMin
		}
		if !isLate {
			continue
		}
		if minOfDay >= curfewMin {
			item.LateMinutes = minOfDay - curfewMin
		} else {
			item.LateMinutes = (24*60 - curfewMin) + minOfDay
		}
		item.LocalTimeStr = lt.Format("2006-01-02 15:04:05")
		lateList = append(lateList, item)
	}
	if err := rows.Err(); err != nil {
		return nil, err
	}

	studentQuery := `
		SELECT p.person_uuid, p.person_no, p.name, COALESCE(b.name, '未分配楼栋'), p.room_no, p.created_at,
		       MAX(l.occurred_at) FILTER (WHERE l.event_type IN ('PASS', 'LATE_RETURN') AND l.direction IN ('IN', 'BOTH')) AS last_in_at,
		       MAX(l.occurred_at) FILTER (WHERE l.event_type IN ('PASS', 'LATE_RETURN') AND l.direction = 'OUT') AS last_out_at
		FROM persons p
		LEFT JOIN buildings b ON b.id = p.home_building_id
		LEFT JOIN access_logs l ON l.person_uuid = p.person_uuid
		WHERE p.is_deleted = FALSE AND p.status = 'ACTIVE' AND p.person_type = 'STUDENT'`
	sArgs := []any{}
	if q.BuildingID != nil {
		studentQuery += ` AND p.home_building_id = $1`
		sArgs = append(sArgs, *q.BuildingID)
	}
	studentQuery += ` GROUP BY p.person_uuid, p.person_no, p.name, b.name, p.room_no, p.created_at ORDER BY p.person_no ASC`

	sRows, err := s.pool.Query(ctx, studentQuery, sArgs...)
	if err != nil {
		return nil, err
	}
	defer sRows.Close()

	analyzed := 0
	outsideNow := 0
	absentList := make([]ConsecutiveAbsentItem, 0)
	for sRows.Next() {
		var pUUID uuid.UUID
		var pNo, pName, bName, roomNo string
		var createdAt time.Time
		var lastIn, lastOut *time.Time
		if err := sRows.Scan(&pUUID, &pNo, &pName, &bName, &roomNo, &createdAt, &lastIn, &lastOut); err != nil {
			return nil, err
		}
		analyzed++

		dormState := "NO_RECORD"
		if lastOut != nil && (lastIn == nil || lastOut.After(*lastIn)) {
			dormState = "OUTSIDE"
			outsideNow++
		} else if lastIn != nil {
			dormState = "IN_DORM"
		}

		refTime := createdAt
		if lastIn != nil {
			refTime = *lastIn
		} else if lastOut != nil {
			refTime = *lastOut
		}
		absentDays := int(now.Sub(refTime).Hours() / 24)
		if absentDays < q.AbsentDays {
			continue
		}

		sev := "WARN"
		if absentDays >= q.AbsentDays+1 || dormState == "OUTSIDE" {
			sev = "CRITICAL"
		}
		absentList = append(absentList, ConsecutiveAbsentItem{
			PersonUUID:   pUUID,
			PersonNo:     pNo,
			PersonName:   pName,
			BuildingName: bName,
			RoomNo:       roomNo,
			DormState:    dormState,
			LastInAt:     lastIn,
			LastOutAt:    lastOut,
			AbsentDays:   absentDays,
			Severity:     sev,
		})
	}
	if err := sRows.Err(); err != nil {
		return nil, err
	}

	return &CurfewStatsResponse{
		CurfewTime:        curfewStr,
		MorningTime:       morningStr,
		AbsentThreshold:   q.AbsentDays,
		LookbackDays:      q.LookbackDays,
		AnalyzedStudents:  analyzed,
		LateCount:         len(lateList),
		AbsentCount:       len(absentList),
		OutsideNowCount:   outsideNow,
		LateReturns:       lateList,
		ConsecutiveAbsent: absentList,
	}, nil
}

func (s *AuditService) ExportCurfewCSV(ctx context.Context, q CurfewQuery) ([]byte, error) {
	stats, err := s.GetCurfewStats(ctx, q)
	if err != nil {
		return nil, err
	}
	loc := loadLocalZone()
	var buf bytes.Buffer
	buf.WriteString("\xEF\xBB\xBF")
	w := csv.NewWriter(&buf)
	_ = w.Write([]string{"预警类别", "级别", "学号", "姓名", "楼栋", "宿舍号", "记录时间/最近进门", "详情/超出分钟/未归天数"})
	for _, lr := range stats.LateReturns {
		_ = w.Write([]string{
			"晚归",
			"WARN",
			lr.PersonNo,
			lr.PersonName,
			lr.BuildingName,
			lr.RoomNo,
			lr.LocalTimeStr,
			fmt.Sprintf("%s 门禁 · 晚归 %d 分钟", lr.DeviceCode, lr.LateMinutes),
		})
	}
	for _, ab := range stats.ConsecutiveAbsent {
		lastIn := "无记录"
		if ab.LastInAt != nil {
			lastIn = ab.LastInAt.In(loc).Format("2006-01-02 15:04:05")
		}
		_ = w.Write([]string{
			"连续未归",
			ab.Severity,
			ab.PersonNo,
			ab.PersonName,
			ab.BuildingName,
			ab.RoomNo,
			lastIn,
			fmt.Sprintf("状态 %s · 已 %d 天未归", ab.DormState, ab.AbsentDays),
		})
	}
	w.Flush()
	if err := w.Error(); err != nil {
		return nil, err
	}
	return buf.Bytes(), nil
}

func (s *AuditService) GetCurfewPolicy(ctx context.Context) (CurfewPolicy, error) {
	def := DefaultCurfewPolicy()
	if s.pool == nil {
		return def, nil
	}
	var raw []byte
	err := s.pool.QueryRow(ctx, `SELECT value_json FROM system_settings WHERE setting_key = 'curfew_policy'`).Scan(&raw)
	if err != nil {
		return def, nil
	}
	var p CurfewPolicy
	if err := json.Unmarshal(raw, &p); err != nil {
		return def, nil
	}
	return normalizeCurfewPolicy(p), nil
}

func (s *AuditService) UpdateCurfewPolicy(ctx context.Context, in CurfewPolicy, mqttClient *mqtt.Client) (CurfewPolicy, error) {
	p := normalizeCurfewPolicy(in)
	raw, err := json.Marshal(p)
	if err != nil {
		return p, err
	}
	_, err = s.pool.Exec(ctx,
		`INSERT INTO system_settings (setting_key, value_json, updated_at)
		 VALUES ('curfew_policy', $1, NOW())
		 ON CONFLICT (setting_key) DO UPDATE SET value_json = EXCLUDED.value_json, updated_at = NOW()`,
		raw,
	)
	if err != nil {
		return p, err
	}

	if mqttClient != nil && mqttClient.IsConnected() {
		rows, qErr := s.pool.Query(ctx, `SELECT device_id FROM devices WHERE status <> 'DISABLED'`)
		if qErr == nil {
			defer rows.Close()
			params := map[string]any{
				"curfew_enabled":    p.Enabled,
				"curfew_start":      p.CurfewTime,
				"curfew_end":        p.MorningTime,
				"curfew_block_exit": p.BlockExit,
			}
			for rows.Next() {
				var devID uuid.UUID
				if scanErr := rows.Scan(&devID); scanErr == nil {
					_ = mqttClient.PublishCommand(devID.String(), "UPDATE_CONFIG", params, 120)
				}
			}
		}
	}

	return p, nil
}
