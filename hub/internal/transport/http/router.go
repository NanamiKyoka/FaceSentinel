package http

import (
	"encoding/json"
	"errors"
	"io"
	"net/http"
	"strconv"
	"strings"
	"time"

	"facesentinel/hub/internal/extractor"
	"facesentinel/hub/internal/mqtt"
	"facesentinel/hub/internal/service"

	"github.com/gin-gonic/gin"
	"github.com/google/uuid"
	"github.com/jackc/pgx/v5"
	"github.com/jackc/pgx/v5/pgxpool"
)

type Server struct {
	pool      *pgxpool.Pool
	mqtt      *mqtt.Client
	extractor *extractor.Client
	auth      *service.AuthService
	space     *service.SpaceService
	device    *service.DeviceService
	person    *service.PersonService
	sync      *service.SyncService
	audit     *service.AuditService
}

func NewRouter(
	pool *pgxpool.Pool,
	mqttClient *mqtt.Client,
	extClient *extractor.Client,
	authSvc *service.AuthService,
	spaceSvc *service.SpaceService,
	deviceSvc *service.DeviceService,
	personSvc *service.PersonService,
	syncSvc *service.SyncService,
	auditSvc *service.AuditService,
) *gin.Engine {
	s := &Server{
		pool:      pool,
		mqtt:      mqttClient,
		extractor: extClient,
		auth:      authSvc,
		space:     spaceSvc,
		device:    deviceSvc,
		person:    personSvc,
		sync:      syncSvc,
		audit:     auditSvc,
	}

	r := gin.New()
	r.Use(gin.Logger(), gin.Recovery())

	v1 := r.Group("/api/v1")
	v1.GET("/health", s.handleHealth)
	v1.POST("/admin/login", s.handleAdminLogin)

	edgePub := v1.Group("/edge")
	edgePub.Use(s.serverTimeMiddleware())
	{
		edgePub.POST("/pair/request", s.handlePairRequest)
		edgePub.GET("/pair/status", s.handlePairStatus)
	}

	edgeAuth := v1.Group("/edge")
	edgeAuth.Use(s.serverTimeMiddleware(), s.edgeAuthMiddleware())
	{
		edgeAuth.GET("/sync/changes", s.handleSyncChanges)
		edgeAuth.GET("/sync/snapshot", s.handleSyncSnapshot)
		edgeAuth.POST("/logs/batch", s.handleLogsBatch)
		edgeAuth.POST("/snapshots/:log_uuid", s.handleSnapshotUpload)
		edgeAuth.POST("/alerts/batch", s.handleAlertsBatch)
	}

	admin := v1.Group("/admin")
	admin.Use(s.adminAuthMiddleware())
	{
		admin.GET("/zones", s.handleListZones)
		admin.POST("/zones", s.handleCreateZone)
		admin.GET("/buildings", s.handleListBuildings)
		admin.POST("/buildings", s.handleCreateBuilding)

		admin.GET("/devices", s.handleListDevices)
		admin.GET("/devices/pairing", s.handleListPendingPairings)
		admin.POST("/devices/pair/approve", s.handleApprovePairing)
		admin.POST("/devices/:device_id/command", s.handleDeviceCommand)

		admin.GET("/persons", s.handleListPersons)
		admin.POST("/persons/enroll", s.handleEnrollPerson)
		admin.DELETE("/persons/:person_uuid", s.handleDeletePerson)

		admin.GET("/groups", s.handleListGroups)
		admin.POST("/groups", s.handleCreateGroup)
		admin.POST("/groups/:group_id/targets", s.handleBindGroupTarget)
		admin.POST("/groups/:group_id/members", s.handleAddGroupMember)
		admin.DELETE("/groups/:group_id/members/:person_uuid", s.handleRemoveGroupMember)

		admin.GET("/logs", s.handleListLogs)
	}

	return r
}

func (s *Server) serverTimeMiddleware() gin.HandlerFunc {
	return func(c *gin.Context) {
		c.Header("X-Server-Time-Ms", strconv.FormatInt(time.Now().UnixMilli(), 10))
		c.Next()
	}
}

func (s *Server) edgeAuthMiddleware() gin.HandlerFunc {
	return func(c *gin.Context) {
		devIDStr := c.GetHeader("X-Device-Id")
		devID, err := uuid.Parse(devIDStr)
		if err != nil {
			c.AbortWithStatusJSON(http.StatusUnauthorized, gin.H{"detail": "missing or invalid X-Device-Id"})
			return
		}
		token := extractBearer(c.GetHeader("Authorization"))
		if token == "" {
			c.AbortWithStatusJSON(http.StatusUnauthorized, gin.H{"detail": "missing bearer token"})
			return
		}
		auth, err := s.device.AuthenticateDevice(c.Request.Context(), devID, token)
		if err != nil {
			c.AbortWithStatusJSON(http.StatusUnauthorized, gin.H{"detail": "device authentication failed"})
			return
		}
		c.Set("deviceAuth", *auth)
		c.Next()
	}
}

func (s *Server) adminAuthMiddleware() gin.HandlerFunc {
	return func(c *gin.Context) {
		token := extractBearer(c.GetHeader("Authorization"))
		if token == "" {
			c.AbortWithStatusJSON(http.StatusUnauthorized, gin.H{"detail": "missing bearer token"})
			return
		}
		claims, err := s.auth.ParseToken(token)
		if err != nil {
			c.AbortWithStatusJSON(http.StatusUnauthorized, gin.H{"detail": "invalid token"})
			return
		}
		c.Set("adminClaims", claims)
		c.Next()
	}
}

func extractBearer(header string) string {
	if !strings.HasPrefix(header, "Bearer ") {
		return ""
	}
	return strings.TrimSpace(strings.TrimPrefix(header, "Bearer "))
}

func (s *Server) handleHealth(c *gin.Context) {
	pgOK := s.pool.Ping(c.Request.Context()) == nil
	mqttOK := s.mqtt != nil && s.mqtt.IsConnected()
	extHealth, extErr := s.extractor.Health(c.Request.Context())
	extOK := extErr == nil && extHealth != nil && extHealth.RecognizerReady

	statusCode := http.StatusOK
	if !pgOK {
		statusCode = http.StatusServiceUnavailable
	}
	c.JSON(statusCode, gin.H{
		"status":       "ok",
		"postgres_ok":  pgOK,
		"mqtt_ok":      mqttOK,
		"extractor_ok": extOK,
		"server_time":  time.Now().UnixMilli(),
	})
}

func (s *Server) handleAdminLogin(c *gin.Context) {
	var req struct {
		Username string `json:"username" binding:"required"`
		Password string `json:"password" binding:"required"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	token, err := s.auth.Login(c.Request.Context(), req.Username, req.Password)
	if err != nil {
		c.JSON(http.StatusUnauthorized, gin.H{"detail": "invalid credentials"})
		return
	}
	c.JSON(http.StatusOK, gin.H{"access_token": token, "token_type": "Bearer"})
}

func (s *Server) handlePairRequest(c *gin.Context) {
	var req struct {
		HwUID      string `json:"hw_uid" binding:"required"`
		IP         string `json:"ip"`
		AppVersion string `json:"app_version"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	ip := req.IP
	if ip == "" {
		ip = c.ClientIP()
	}
	sess, err := s.device.RequestPairing(c.Request.Context(), req.HwUID, ip, req.AppVersion)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, sess)
}

func (s *Server) handlePairStatus(c *gin.Context) {
	hwUID := c.Query("hw_uid")
	pollToken := c.Query("poll_token")
	if hwUID == "" || pollToken == "" {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "hw_uid and poll_token are required"})
		return
	}
	st, err := s.device.PollPairingStatus(c.Request.Context(), hwUID, pollToken)
	if errors.Is(err, service.ErrPairingInvalid) {
		c.JSON(http.StatusNotFound, gin.H{"detail": err.Error()})
		return
	}
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, st)
}

func (s *Server) handleApprovePairing(c *gin.Context) {
	var req struct {
		PairingCode string    `json:"pairing_code" binding:"required"`
		DeviceCode  string    `json:"device_code" binding:"required"`
		Name        string    `json:"name"`
		BuildingID  uuid.UUID `json:"building_id" binding:"required"`
		Direction   string    `json:"direction"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	dev, err := s.device.ApprovePairing(c.Request.Context(), req.PairingCode, req.DeviceCode, req.Name, req.BuildingID, req.Direction)
	if errors.Is(err, service.ErrPairingInvalid) {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, dev)
}

func (s *Server) handleListDevices(c *gin.Context) {
	list, err := s.device.ListDevices(c.Request.Context())
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, list)
}

func (s *Server) handleListPendingPairings(c *gin.Context) {
	list, err := s.device.ListPendingPairings(c.Request.Context())
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, list)
}

func (s *Server) handleDeviceCommand(c *gin.Context) {
	devID, err := uuid.Parse(c.Param("device_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid device_id"})
		return
	}
	var req struct {
		Action string         `json:"action" binding:"required"`
		Params map[string]any `json:"params"`
		TTLSec int64          `json:"ttl_sec"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	err = s.device.SendCommand(c.Request.Context(), devID, req.Action, req.Params, req.TTLSec)
	if errors.Is(err, pgx.ErrNoRows) {
		c.JSON(http.StatusNotFound, gin.H{"detail": "device not found"})
		return
	}
	if err != nil {
		c.JSON(http.StatusBadGateway, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"dispatched": true})
}

func (s *Server) handleListZones(c *gin.Context) {
	list, err := s.space.ListZones(c.Request.Context())
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, list)
}

func (s *Server) handleCreateZone(c *gin.Context) {
	var req struct {
		Code        string `json:"code" binding:"required"`
		Name        string `json:"name" binding:"required"`
		Description string `json:"description"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	z, err := s.space.CreateZone(c.Request.Context(), req.Code, req.Name, req.Description)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusCreated, z)
}

func (s *Server) handleListBuildings(c *gin.Context) {
	list, err := s.space.ListBuildings(c.Request.Context())
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, list)
}

func (s *Server) handleCreateBuilding(c *gin.Context) {
	var req struct {
		ZoneID       uuid.UUID `json:"zone_id" binding:"required"`
		Code         string    `json:"code" binding:"required"`
		Name         string    `json:"name" binding:"required"`
		Floors       int       `json:"floors"`
		GenderPolicy string    `json:"gender_policy"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	b, err := s.space.CreateBuilding(c.Request.Context(), req.ZoneID, req.Code, req.Name, req.Floors, req.GenderPolicy)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusCreated, b)
}

func (s *Server) handleListPersons(c *gin.Context) {
	limit, _ := strconv.Atoi(c.DefaultQuery("limit", "100"))
	list, err := s.person.ListPersons(c.Request.Context(), limit)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, list)
}

func (s *Server) handleEnrollPerson(c *gin.Context) {
	personNo := strings.TrimSpace(c.PostForm("person_no"))
	name := strings.TrimSpace(c.PostForm("name"))
	if personNo == "" || name == "" {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "person_no and name are required"})
		return
	}

	fileHeader, err := c.FormFile("photo")
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "photo file is required"})
		return
	}
	f, err := fileHeader.Open()
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	defer f.Close()
	photoBytes, err := io.ReadAll(f)
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}

	var homeBldgID *uuid.UUID
	if raw := strings.TrimSpace(c.PostForm("home_building_id")); raw != "" {
		id, err := uuid.Parse(raw)
		if err != nil {
			c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid home_building_id"})
			return
		}
		homeBldgID = &id
	}

	var groupID *uuid.UUID
	if raw := strings.TrimSpace(c.PostForm("group_id")); raw != "" {
		id, err := uuid.Parse(raw)
		if err != nil {
			c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid group_id"})
			return
		}
		groupID = &id
	}

	var validFrom, validTo *time.Time
	if raw := strings.TrimSpace(c.PostForm("valid_from")); raw != "" {
		if ts, err := strconv.ParseInt(raw, 10, 64); err == nil {
			t := time.Unix(ts, 0).UTC()
			validFrom = &t
		}
	}
	if raw := strings.TrimSpace(c.PostForm("valid_to")); raw != "" {
		if ts, err := strconv.ParseInt(raw, 10, 64); err == nil {
			t := time.Unix(ts, 0).UTC()
			validTo = &t
		}
	}

	p, err := s.person.EnrollPerson(c.Request.Context(), service.EnrollInput{
		PersonNo:       personNo,
		Name:           name,
		Gender:         strings.TrimSpace(c.PostForm("gender")),
		PhoneMasked:    strings.TrimSpace(c.PostForm("phone_masked")),
		Department:     strings.TrimSpace(c.PostForm("department")),
		PersonType:     strings.TrimSpace(c.PostForm("person_type")),
		HomeBuildingID: homeBldgID,
		RoomNo:         strings.TrimSpace(c.PostForm("room_no")),
		GroupID:        groupID,
		ValidFrom:      validFrom,
		ValidTo:        validTo,
		PhotoFilename:  fileHeader.Filename,
		PhotoBytes:     photoBytes,
	})
	if errors.Is(err, service.ErrGenderPolicyViolation) {
		c.JSON(http.StatusUnprocessableEntity, gin.H{"detail": err.Error()})
		return
	}
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusCreated, p)
}

func (s *Server) handleDeletePerson(c *gin.Context) {
	personUUID, err := uuid.Parse(c.Param("person_uuid"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid person_uuid"})
		return
	}
	err = s.person.DeletePerson(c.Request.Context(), personUUID)
	if errors.Is(err, pgx.ErrNoRows) {
		c.JSON(http.StatusNotFound, gin.H{"detail": "person not found"})
		return
	}
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"deleted": personUUID})
}

func (s *Server) handleListGroups(c *gin.Context) {
	list, err := s.person.ListAccessGroups(c.Request.Context())
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, list)
}

func (s *Server) handleCreateGroup(c *gin.Context) {
	var req struct {
		Name            string          `json:"name" binding:"required"`
		ScopeType       string          `json:"scope_type"`
		DefaultSchedule json.RawMessage `json:"default_schedule_json"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	g, err := s.person.CreateAccessGroup(c.Request.Context(), req.Name, req.ScopeType, req.DefaultSchedule)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusCreated, g)
}

func (s *Server) handleBindGroupTarget(c *gin.Context) {
	groupID, err := uuid.Parse(c.Param("group_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid group_id"})
		return
	}
	var req struct {
		TargetType string     `json:"target_type" binding:"required"`
		TargetID   *uuid.UUID `json:"target_id"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	if err := s.person.BindGroupTarget(c.Request.Context(), groupID, req.TargetType, req.TargetID); err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"bound": true})
}

func (s *Server) handleAddGroupMember(c *gin.Context) {
	groupID, err := uuid.Parse(c.Param("group_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid group_id"})
		return
	}
	var req struct {
		PersonUUID   uuid.UUID       `json:"person_uuid" binding:"required"`
		ValidFrom    *int64          `json:"valid_from"`
		ValidTo      *int64          `json:"valid_to"`
		ScheduleJSON json.RawMessage `json:"schedule_json"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	var vf, vt *time.Time
	if req.ValidFrom != nil {
		t := time.Unix(*req.ValidFrom, 0).UTC()
		vf = &t
	}
	if req.ValidTo != nil {
		t := time.Unix(*req.ValidTo, 0).UTC()
		vt = &t
	}
	err = s.person.AddGroupMember(c.Request.Context(), groupID, req.PersonUUID, vf, vt, req.ScheduleJSON)
	if errors.Is(err, service.ErrGenderPolicyViolation) {
		c.JSON(http.StatusUnprocessableEntity, gin.H{"detail": err.Error()})
		return
	}
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"added": true})
}

func (s *Server) handleRemoveGroupMember(c *gin.Context) {
	groupID, err := uuid.Parse(c.Param("group_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid group_id"})
		return
	}
	personUUID, err := uuid.Parse(c.Param("person_uuid"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid person_uuid"})
		return
	}
	err = s.person.RemoveGroupMember(c.Request.Context(), groupID, personUUID)
	if errors.Is(err, pgx.ErrNoRows) {
		c.JSON(http.StatusNotFound, gin.H{"detail": "member not found in group"})
		return
	}
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"removed": true})
}

func (s *Server) handleSyncChanges(c *gin.Context) {
	auth := c.MustGet("deviceAuth").(service.DeviceAuth)
	sinceSeq, _ := strconv.ParseInt(c.DefaultQuery("since_seq", "0"), 10, 64)
	limit, _ := strconv.Atoi(c.DefaultQuery("limit", "200"))

	resp, err := s.sync.GetChanges(c.Request.Context(), auth, sinceSeq, limit)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, resp)
}

func (s *Server) handleSyncSnapshot(c *gin.Context) {
	auth := c.MustGet("deviceAuth").(service.DeviceAuth)
	resp, err := s.sync.GetSnapshot(c.Request.Context(), auth)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.Header("X-Snapshot-Seq", strconv.FormatInt(resp.SnapshotSeq, 10))
	c.JSON(http.StatusOK, resp)
}

func (s *Server) handleLogsBatch(c *gin.Context) {
	auth := c.MustGet("deviceAuth").(service.DeviceAuth)
	var req struct {
		Logs []service.LogBatchItem `json:"logs" binding:"required"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	res, err := s.audit.IngestLogsBatch(c.Request.Context(), auth, req.Logs)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, res)
}

func (s *Server) handleSnapshotUpload(c *gin.Context) {
	auth := c.MustGet("deviceAuth").(service.DeviceAuth)
	logUUID, err := uuid.Parse(c.Param("log_uuid"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid log_uuid"})
		return
	}
	var jpegBytes []byte
	if fh, err := c.FormFile("snapshot"); err == nil {
		f, err := fh.Open()
		if err != nil {
			c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
			return
		}
		defer f.Close()
		jpegBytes, err = io.ReadAll(f)
		if err != nil {
			c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
			return
		}
	} else {
		jpegBytes, err = io.ReadAll(c.Request.Body)
		if err != nil || len(jpegBytes) == 0 {
			c.JSON(http.StatusBadRequest, gin.H{"detail": "empty snapshot body"})
			return
		}
	}
	relPath, err := s.audit.SaveSnapshot(c.Request.Context(), auth, logUUID, jpegBytes)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"snapshot_path": relPath})
}

func (s *Server) handleAlertsBatch(c *gin.Context) {
	auth := c.MustGet("deviceAuth").(service.DeviceAuth)
	var req struct {
		Alerts []service.AlertBatchItem `json:"alerts" binding:"required"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	accepted, err := s.audit.IngestAlertsBatch(c.Request.Context(), auth, req.Alerts)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"accepted_uuids": accepted})
}

func (s *Server) handleListLogs(c *gin.Context) {
	limit, _ := strconv.Atoi(c.DefaultQuery("limit", "100"))
	list, err := s.audit.ListRecentLogs(c.Request.Context(), limit)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, list)
}
