package http

import (
	"encoding/json"
	"errors"
	"io"
	"io/fs"
	"net/http"
	"os"
	"path"
	"path/filepath"
	"strconv"
	"strings"
	"time"

	"facesentinel/hub/internal/extractor"
	"facesentinel/hub/internal/mqtt"
	"facesentinel/hub/internal/service"
	"facesentinel/hub/webui"

	"github.com/gin-gonic/gin"
	"github.com/google/uuid"
	"github.com/jackc/pgx/v5"
	"github.com/jackc/pgx/v5/pgxpool"
)

type Server struct {
	pool       *pgxpool.Pool
	mqtt       *mqtt.Client
	extractor  *extractor.Client
	auth       *service.AuthService
	space      *service.SpaceService
	device     *service.DeviceService
	person     *service.PersonService
	sync       *service.SyncService
	audit      *service.AuditService
	ota        *service.OtaService
	storageDir string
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
	otaSvc *service.OtaService,
	storageDir string,
) *gin.Engine {
	s := &Server{
		pool:       pool,
		mqtt:       mqttClient,
		extractor:  extClient,
		auth:       authSvc,
		space:      spaceSvc,
		device:     deviceSvc,
		person:     personSvc,
		sync:       syncSvc,
		audit:      auditSvc,
		ota:        otaSvc,
		storageDir: storageDir,
	}

	if os.Getenv("GIN_MODE") == "" {
		gin.SetMode(gin.ReleaseMode)
	}
	r := gin.New()
	r.MaxMultipartMemory = 32 << 20
	r.Use(gin.Logger(), gin.Recovery(), securityHeadersMiddleware())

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
		edgeAuth.GET("/ota/manifest/:release_id", s.handleEdgeOtaManifest)
		edgeAuth.GET("/ota/files/:release_id", s.handleEdgeOtaFile)
		edgeAuth.POST("/ota/report", s.handleEdgeOtaReport)
	}

	admin := v1.Group("/admin")
	admin.Use(s.adminAuthMiddleware())
	{
		admin.GET("/me", s.handleAdminMe)
		admin.POST("/change-password", s.handleChangePassword)
		admin.GET("/overview", s.handleOverview)
		admin.GET("/zones", s.handleListZones)
		admin.POST("/zones", s.requireSuperAdmin(), s.handleCreateZone)
		admin.GET("/buildings", s.handleListBuildings)
		admin.POST("/buildings", s.requireSuperAdmin(), s.handleCreateBuilding)

		admin.GET("/devices", s.handleListDevices)
		admin.PATCH("/devices/:device_id", s.requireSuperAdmin(), s.handleUpdateDevice)
		admin.DELETE("/devices/:device_id", s.requireSuperAdmin(), s.handleDeleteDevice)
		admin.GET("/devices/pairing", s.requireSuperAdmin(), s.handleListPendingPairings)
		admin.POST("/devices/pair/approve", s.requireSuperAdmin(), s.handleApprovePairing)
		admin.POST("/devices/:device_id/command", s.handleDeviceCommand)

		admin.GET("/persons", s.handleListPersons)
		admin.POST("/persons/enroll", s.requireSuperAdmin(), s.handleEnrollPerson)
		admin.POST("/persons/batch-import", s.requireSuperAdmin(), s.handleBatchImportPersons)
		admin.PUT("/persons/:person_uuid", s.requireSuperAdmin(), s.handleUpdatePerson)
		admin.DELETE("/persons/:person_uuid", s.requireSuperAdmin(), s.handleDeletePerson)
		admin.GET("/persons/:person_uuid/photo", s.handlePersonPhoto)
		admin.GET("/persons/:person_uuid/embeddings", s.requireSuperAdmin(), s.handleListPersonEmbeddings)
		admin.POST("/persons/:person_uuid/embeddings", s.requireSuperAdmin(), s.handleAddPersonEmbedding)
		admin.DELETE("/persons/:person_uuid/embeddings/:embedding_uuid", s.requireSuperAdmin(), s.handleDeletePersonEmbedding)

		admin.GET("/dorm/curfew-stats", s.handleDormCurfewStats)
		admin.GET("/dorm/curfew-stats/export", s.handleDormCurfewExport)
		admin.GET("/dorm/curfew-policy", s.handleGetCurfewPolicy)
		admin.PUT("/dorm/curfew-policy", s.requireSuperAdmin(), s.handleUpdateCurfewPolicy)

		admin.GET("/groups", s.requireSuperAdmin(), s.handleListGroups)
		admin.POST("/groups", s.requireSuperAdmin(), s.handleCreateGroup)
		admin.DELETE("/groups/:group_id", s.requireSuperAdmin(), s.handleDeleteGroup)
		admin.GET("/groups/:group_id/details", s.requireSuperAdmin(), s.handleGroupDetails)
		admin.POST("/groups/:group_id/targets", s.requireSuperAdmin(), s.handleBindGroupTarget)
		admin.DELETE("/groups/:group_id/targets/:target_id", s.requireSuperAdmin(), s.handleUnbindGroupTarget)
		admin.POST("/groups/:group_id/members", s.requireSuperAdmin(), s.handleAddGroupMember)
		admin.DELETE("/groups/:group_id/members/:person_uuid", s.requireSuperAdmin(), s.handleRemoveGroupMember)

		admin.GET("/logs", s.handleListLogs)
		admin.GET("/logs/export", s.handleExportLogs)
		admin.GET("/alerts", s.handleListAlerts)
		admin.POST("/alerts/:alert_uuid/resolve", s.handleResolveAlert)
		admin.GET("/snapshots/*filepath", s.handleAdminSnapshot)

		admin.GET("/ota/releases", s.requireSuperAdmin(), s.handleListOtaReleases)
		admin.POST("/ota/releases", s.requireSuperAdmin(), s.handleCreateOtaRelease)
		admin.POST("/ota/releases/:release_id/rollout", s.requireSuperAdmin(), s.handleRolloutOta)
		admin.GET("/ota/tasks", s.requireSuperAdmin(), s.handleListOtaTasks)

		admin.GET("/users", s.requireSuperAdmin(), s.handleListUsers)
		admin.POST("/users", s.requireSuperAdmin(), s.handleCreateUser)
		admin.DELETE("/users/:user_id", s.requireSuperAdmin(), s.handleDeleteUser)
	}

	if distFS, err := webui.DistFS(); err == nil {
		httpFS := http.FS(distFS)
		fileServer := http.FileServer(httpFS)
		r.NoRoute(func(c *gin.Context) {
			if strings.HasPrefix(c.Request.URL.Path, "/api/") {
				c.JSON(http.StatusNotFound, gin.H{"detail": "not found"})
				return
			}
			cleanPath := strings.TrimPrefix(path.Clean("/"+strings.TrimLeft(c.Request.URL.Path, "/")), "/")
			if cleanPath != "" {
				if f, err := distFS.Open(cleanPath); err == nil {
					info, statErr := f.Stat()
					_ = f.Close()
					if statErr == nil && !info.IsDir() {
						fileServer.ServeHTTP(c.Writer, c.Request)
						return
					}
				}
			}
			indexBytes, err := fs.ReadFile(distFS, "index.html")
			if err != nil {
				c.String(http.StatusNotFound, "Web UI not built")
				return
			}
			c.Data(http.StatusOK, "text/html; charset=utf-8", indexBytes)
		})
	}

	return r
}

func securityHeadersMiddleware() gin.HandlerFunc {
	return func(c *gin.Context) {
		c.Header("X-Content-Type-Options", "nosniff")
		c.Header("X-Frame-Options", "SAMEORIGIN")
		c.Header("Referrer-Policy", "strict-origin-when-cross-origin")
		c.Next()
	}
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
			token = strings.TrimSpace(c.Query("token"))
		}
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

func (s *Server) requireSuperAdmin() gin.HandlerFunc {
	return func(c *gin.Context) {
		claims, ok := c.MustGet("adminClaims").(*service.AdminClaims)
		if !ok || claims == nil || claims.Role != "SUPER_ADMIN" {
			c.AbortWithStatusJSON(http.StatusForbidden, gin.H{"detail": "权限不足：仅管理员可执行此操作"})
			return
		}
		c.Next()
	}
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
	token, role, err := s.auth.LoginWithRole(c.Request.Context(), req.Username, req.Password)
	if err != nil {
		c.JSON(http.StatusUnauthorized, gin.H{"detail": "invalid credentials"})
		return
	}
	c.JSON(http.StatusOK, gin.H{
		"access_token": token,
		"token_type":   "Bearer",
		"username":     req.Username,
		"role":         role,
	})
}

func (s *Server) handleAdminMe(c *gin.Context) {
	claims, ok := c.MustGet("adminClaims").(*service.AdminClaims)
	if !ok || claims == nil {
		c.JSON(http.StatusUnauthorized, gin.H{"detail": "invalid admin session"})
		return
	}
	c.JSON(http.StatusOK, gin.H{
		"user_id":  claims.UserID,
		"username": claims.Username,
		"role":     claims.Role,
	})
}

func (s *Server) handleListUsers(c *gin.Context) {
	list, err := s.auth.ListUsers(c.Request.Context())
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, list)
}

func (s *Server) handleCreateUser(c *gin.Context) {
	var req struct {
		Username string `json:"username" binding:"required"`
		Password string `json:"password" binding:"required"`
		Role     string `json:"role" binding:"required"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	u, err := s.auth.CreateUser(c.Request.Context(), strings.TrimSpace(req.Username), req.Password, strings.TrimSpace(req.Role))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusCreated, u)
}

func (s *Server) handleDeleteUser(c *gin.Context) {
	claims, _ := c.MustGet("adminClaims").(*service.AdminClaims)
	uid, err := uuid.Parse(c.Param("user_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid user_id"})
		return
	}
	if err := s.auth.DeleteUser(c.Request.Context(), uid, claims.UserID); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"deleted": uid})
}

func (s *Server) handleChangePassword(c *gin.Context) {
	claims, ok := c.MustGet("adminClaims").(*service.AdminClaims)
	if !ok || claims == nil {
		c.JSON(http.StatusUnauthorized, gin.H{"detail": "invalid admin session"})
		return
	}
	var req struct {
		OldPassword string `json:"old_password" binding:"required"`
		NewPassword string `json:"new_password" binding:"required"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	err := s.auth.ChangePassword(c.Request.Context(), claims.UserID, req.OldPassword, req.NewPassword)
	if errors.Is(err, service.ErrInvalidCredentials) {
		c.JSON(http.StatusUnauthorized, gin.H{"detail": "原密码错误"})
		return
	}
	if errors.Is(err, service.ErrWeakPassword) {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"changed": true})
}

func (s *Server) handleOverview(c *gin.Context) {
	st, err := s.audit.GetOverview(c.Request.Context())
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, st)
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
	claims, _ := c.MustGet("adminClaims").(*service.AdminClaims)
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
	if claims == nil || claims.Role != "SUPER_ADMIN" {
		switch req.Action {
		case "OPEN_DOOR", "LOCK_DOOR", "TRIGGER_EXIT_BUTTON", "SET_DIRECTION", "SLEEP_SCREEN", "WAKE_SCREEN":
		default:
			c.JSON(http.StatusForbidden, gin.H{"detail": "权限不足：门卫仅可执行开门、锁门、通道切换与熄屏控制"})
			return
		}
	}
	if req.Params == nil {
		req.Params = map[string]any{}
	}
	if claims != nil && claims.Username != "" {
		if _, exists := req.Params["operator"]; !exists {
			req.Params["operator"] = claims.Username
		}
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

func (s *Server) handleUpdateDevice(c *gin.Context) {
	devID, err := uuid.Parse(c.Param("device_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid device_id"})
		return
	}
	var req service.UpdateDeviceInput
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	updated, err := s.device.UpdateDeviceConfig(c.Request.Context(), devID, req)
	if errors.Is(err, pgx.ErrNoRows) {
		c.JSON(http.StatusNotFound, gin.H{"detail": "device not found"})
		return
	}
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, updated)
}

func (s *Server) handleDeleteDevice(c *gin.Context) {
	devID, err := uuid.Parse(c.Param("device_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid device_id"})
		return
	}
	err = s.device.DeleteDevice(c.Request.Context(), devID)
	if errors.Is(err, service.ErrDeviceHasLogs) {
		c.JSON(http.StatusConflict, gin.H{"detail": err.Error()})
		return
	}
	if errors.Is(err, pgx.ErrNoRows) {
		c.JSON(http.StatusNotFound, gin.H{"detail": "device not found"})
		return
	}
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"deleted": devID})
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
	var bldgID *uuid.UUID
	if raw := strings.TrimSpace(c.Query("building_id")); raw != "" {
		id, err := uuid.Parse(raw)
		if err != nil {
			c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid building_id"})
			return
		}
		bldgID = &id
	}
	list, err := s.person.ListPersonsFiltered(c.Request.Context(), service.PersonFilter{
		Limit:      limit,
		Keyword:    c.Query("keyword"),
		BuildingID: bldgID,
		Status:     c.Query("status"),
	})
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
	photoBytes, err := io.ReadAll(io.LimitReader(f, 16*1024*1024+1))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	if len(photoBytes) > 16*1024*1024 {
		c.JSON(http.StatusRequestEntityTooLarge, gin.H{"detail": "photo exceeds 16MB limit"})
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

func (s *Server) handleBatchImportPersons(c *gin.Context) {
	fileHeader, err := c.FormFile("file")
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "zip file is required"})
		return
	}
	if fileHeader.Size > 100*1024*1024 {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "zip file exceeds 100MB limit"})
		return
	}
	f, err := fileHeader.Open()
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	defer f.Close()
	zipBytes, err := io.ReadAll(io.LimitReader(f, 100*1024*1024+1))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}

	var defaultBldgID *uuid.UUID
	if raw := strings.TrimSpace(c.PostForm("default_building_id")); raw != "" {
		id, err := uuid.Parse(raw)
		if err != nil {
			c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid default_building_id"})
			return
		}
		defaultBldgID = &id
	}

	var defaultGroupID *uuid.UUID
	if raw := strings.TrimSpace(c.PostForm("default_group_id")); raw != "" {
		id, err := uuid.Parse(raw)
		if err != nil {
			c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid default_group_id"})
			return
		}
		defaultGroupID = &id
	}

	res, err := s.person.BatchImportFromZip(c.Request.Context(), zipBytes, defaultBldgID, defaultGroupID)
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, res)
}

func parseCurfewQuery(c *gin.Context) (service.CurfewQuery, error) {
	absentDays, _ := strconv.Atoi(c.DefaultQuery("absent_days", "2"))
	lookbackDays, _ := strconv.Atoi(c.DefaultQuery("lookback_days", "7"))
	var bldgID *uuid.UUID
	if raw := strings.TrimSpace(c.Query("building_id")); raw != "" {
		id, err := uuid.Parse(raw)
		if err != nil {
			return service.CurfewQuery{}, errors.New("invalid building_id")
		}
		bldgID = &id
	}
	return service.CurfewQuery{
		CurfewTime:   c.DefaultQuery("curfew_time", "23:00"),
		MorningTime:  c.DefaultQuery("morning_time", "05:30"),
		AbsentDays:   absentDays,
		LookbackDays: lookbackDays,
		BuildingID:   bldgID,
	}, nil
}

func (s *Server) handleDormCurfewStats(c *gin.Context) {
	q, err := parseCurfewQuery(c)
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	stats, err := s.audit.GetCurfewStats(c.Request.Context(), q)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, stats)
}

func (s *Server) handleDormCurfewExport(c *gin.Context) {
	q, err := parseCurfewQuery(c)
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	csvBytes, err := s.audit.ExportCurfewCSV(c.Request.Context(), q)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.Header("Content-Disposition", `attachment; filename="dorm_curfew_report.csv"`)
	c.Data(http.StatusOK, "text/csv; charset=utf-8", csvBytes)
}

func (s *Server) handleGetCurfewPolicy(c *gin.Context) {
	p, err := s.audit.GetCurfewPolicy(c.Request.Context())
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, p)
}

func (s *Server) handleUpdateCurfewPolicy(c *gin.Context) {
	var req service.CurfewPolicy
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	p, err := s.audit.UpdateCurfewPolicy(c.Request.Context(), req, s.mqtt)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, p)
}

func (s *Server) handleUpdatePerson(c *gin.Context) {
	personUUID, err := uuid.Parse(c.Param("person_uuid"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid person_uuid"})
		return
	}
	var req struct {
		Name           string  `json:"name" binding:"required"`
		Gender         string  `json:"gender"`
		PhoneMasked    string  `json:"phone_masked"`
		Department     string  `json:"department"`
		PersonType     string  `json:"person_type"`
		HomeBuildingID *string `json:"home_building_id"`
		RoomNo         string  `json:"room_no"`
		Status         string  `json:"status"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	var bldgID *uuid.UUID
	if req.HomeBuildingID != nil && strings.TrimSpace(*req.HomeBuildingID) != "" {
		id, err := uuid.Parse(strings.TrimSpace(*req.HomeBuildingID))
		if err != nil {
			c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid home_building_id"})
			return
		}
		bldgID = &id
	}
	p, err := s.person.UpdatePerson(c.Request.Context(), personUUID, service.UpdatePersonInput{
		Name:           req.Name,
		Gender:         req.Gender,
		PhoneMasked:    req.PhoneMasked,
		Department:     req.Department,
		PersonType:     req.PersonType,
		HomeBuildingID: bldgID,
		RoomNo:         req.RoomNo,
		Status:         req.Status,
	})
	if errors.Is(err, service.ErrGenderPolicyViolation) {
		c.JSON(http.StatusUnprocessableEntity, gin.H{"detail": err.Error()})
		return
	}
	if errors.Is(err, pgx.ErrNoRows) {
		c.JSON(http.StatusNotFound, gin.H{"detail": "person not found"})
		return
	}
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, p)
}

func (s *Server) handleListPersonEmbeddings(c *gin.Context) {
	personUUID, err := uuid.Parse(c.Param("person_uuid"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid person_uuid"})
		return
	}
	list, err := s.person.ListPersonEmbeddings(c.Request.Context(), personUUID)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, list)
}

func (s *Server) handleAddPersonEmbedding(c *gin.Context) {
	personUUID, err := uuid.Parse(c.Param("person_uuid"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid person_uuid"})
		return
	}
	fh, err := c.FormFile("photo")
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "photo file is required"})
		return
	}
	f, err := fh.Open()
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	defer f.Close()
	photoBytes, err := io.ReadAll(io.LimitReader(f, 16*1024*1024+1))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	if len(photoBytes) > 16*1024*1024 {
		c.JSON(http.StatusRequestEntityTooLarge, gin.H{"detail": "photo exceeds 16MB limit"})
		return
	}
	ev, err := s.person.AddPersonEmbedding(c.Request.Context(), personUUID, fh.Filename, photoBytes)
	if errors.Is(err, pgx.ErrNoRows) {
		c.JSON(http.StatusNotFound, gin.H{"detail": "person not found"})
		return
	}
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusCreated, ev)
}

func (s *Server) handleDeletePersonEmbedding(c *gin.Context) {
	personUUID, err := uuid.Parse(c.Param("person_uuid"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid person_uuid"})
		return
	}
	embUUID, err := uuid.Parse(c.Param("embedding_uuid"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid embedding_uuid"})
		return
	}
	err = s.person.DeletePersonEmbedding(c.Request.Context(), personUUID, embUUID)
	if errors.Is(err, pgx.ErrNoRows) {
		c.JSON(http.StatusNotFound, gin.H{"detail": "embedding not found"})
		return
	}
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"deleted": embUUID})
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

func (s *Server) handlePersonPhoto(c *gin.Context) {
	personUUID, err := uuid.Parse(c.Param("person_uuid"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid person_uuid"})
		return
	}
	p, err := s.person.GetPersonPhotoPath(c.Request.Context(), personUUID)
	if err != nil {
		c.Status(http.StatusNotFound)
		return
	}
	if _, err := os.Stat(p); err != nil {
		c.Status(http.StatusNotFound)
		return
	}
	c.File(p)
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

func (s *Server) handleGroupDetails(c *gin.Context) {
	groupID, err := uuid.Parse(c.Param("group_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid group_id"})
		return
	}
	details, err := s.person.GetGroupDetails(c.Request.Context(), groupID)
	if errors.Is(err, pgx.ErrNoRows) {
		c.JSON(http.StatusNotFound, gin.H{"detail": "group not found"})
		return
	}
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, details)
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

func (s *Server) handleUnbindGroupTarget(c *gin.Context) {
	groupID, err := uuid.Parse(c.Param("group_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid group_id"})
		return
	}
	targetID, err := uuid.Parse(c.Param("target_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid target_id"})
		return
	}
	err = s.person.UnbindGroupTarget(c.Request.Context(), groupID, targetID)
	if errors.Is(err, pgx.ErrNoRows) {
		c.JSON(http.StatusNotFound, gin.H{"detail": "group target not found"})
		return
	}
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"unbound": true})
}

func (s *Server) handleDeleteGroup(c *gin.Context) {
	groupID, err := uuid.Parse(c.Param("group_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid group_id"})
		return
	}
	err = s.person.DeleteGroup(c.Request.Context(), groupID)
	if errors.Is(err, pgx.ErrNoRows) {
		c.JSON(http.StatusNotFound, gin.H{"detail": "group not found"})
		return
	}
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"deleted": groupID})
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
		jpegBytes, err = io.ReadAll(io.LimitReader(f, 8*1024*1024+1))
		if err != nil {
			c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
			return
		}
		if len(jpegBytes) > 8*1024*1024 {
			c.JSON(http.StatusRequestEntityTooLarge, gin.H{"detail": "snapshot exceeds 8MB limit"})
			return
		}
	} else {
		jpegBytes, err = io.ReadAll(io.LimitReader(c.Request.Body, 8*1024*1024+1))
		if err != nil || len(jpegBytes) == 0 {
			c.JSON(http.StatusBadRequest, gin.H{"detail": "empty snapshot body"})
			return
		}
		if len(jpegBytes) > 8*1024*1024 {
			c.JSON(http.StatusRequestEntityTooLarge, gin.H{"detail": "snapshot exceeds 8MB limit"})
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

func parseLogFilter(c *gin.Context, defaultLimit int) (service.LogFilter, error) {
	limit, _ := strconv.Atoi(c.DefaultQuery("limit", strconv.Itoa(defaultLimit)))
	var devID *uuid.UUID
	if raw := strings.TrimSpace(c.Query("device_id")); raw != "" {
		id, err := uuid.Parse(raw)
		if err != nil {
			return service.LogFilter{}, errors.New("invalid device_id")
		}
		devID = &id
	}
	var since, until *time.Time
	if raw := strings.TrimSpace(c.Query("since")); raw != "" {
		if ts, err := strconv.ParseInt(raw, 10, 64); err == nil {
			t := time.Unix(ts, 0).UTC()
			since = &t
		} else if t, err := time.Parse(time.RFC3339, raw); err == nil {
			since = &t
		}
	}
	if raw := strings.TrimSpace(c.Query("until")); raw != "" {
		if ts, err := strconv.ParseInt(raw, 10, 64); err == nil {
			t := time.Unix(ts, 0).UTC()
			until = &t
		} else if t, err := time.Parse(time.RFC3339, raw); err == nil {
			until = &t
		}
	}
	return service.LogFilter{
		Limit:     limit,
		DeviceID:  devID,
		EventType: c.Query("event_type"),
		Direction: c.Query("direction"),
		Keyword:   c.Query("keyword"),
		Since:     since,
		Until:     until,
	}, nil
}

func (s *Server) handleListLogs(c *gin.Context) {
	f, err := parseLogFilter(c, 100)
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	list, err := s.audit.ListRecentLogsFiltered(c.Request.Context(), f)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, list)
}

func (s *Server) handleExportLogs(c *gin.Context) {
	f, err := parseLogFilter(c, 2000)
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	csvBytes, err := s.audit.ExportLogsCSV(c.Request.Context(), f)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.Header("Content-Disposition", `attachment; filename="access_logs.csv"`)
	c.Data(http.StatusOK, "text/csv; charset=utf-8", csvBytes)
}

func (s *Server) handleListAlerts(c *gin.Context) {
	limit, _ := strconv.Atoi(c.DefaultQuery("limit", "100"))
	list, err := s.audit.ListAlerts(c.Request.Context(), limit)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, list)
}

func (s *Server) handleResolveAlert(c *gin.Context) {
	alertUUID, err := uuid.Parse(c.Param("alert_uuid"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid alert_uuid"})
		return
	}
	if err := s.audit.ResolveAlert(c.Request.Context(), alertUUID); err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"resolved": true})
}

func (s *Server) handleAdminSnapshot(c *gin.Context) {
	relSlash := strings.TrimPrefix(path.Clean("/"+strings.TrimLeft(c.Param("filepath"), "/")), "/")
	abs := filepath.Join(s.storageDir, filepath.FromSlash(relSlash))
	base, _ := filepath.Abs(s.storageDir)
	target, _ := filepath.Abs(abs)
	if target != base && !strings.HasPrefix(target, base+string(filepath.Separator)) {
		c.Status(http.StatusForbidden)
		return
	}
	if _, err := os.Stat(target); err != nil {
		c.Status(http.StatusNotFound)
		return
	}
	c.File(target)
}

func (s *Server) handleListOtaReleases(c *gin.Context) {
	list, err := s.ota.ListReleases(c.Request.Context())
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, list)
}

func (s *Server) handleCreateOtaRelease(c *gin.Context) {
	version := strings.TrimSpace(c.PostForm("version"))
	if version == "" {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "version is required"})
		return
	}
	fh, err := c.FormFile("file")
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "artifact file is required"})
		return
	}
	f, err := fh.Open()
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	defer f.Close()
	data, err := io.ReadAll(io.LimitReader(f, 256*1024*1024+1))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	if len(data) > 256*1024*1024 {
		c.JSON(http.StatusRequestEntityTooLarge, gin.H{"detail": "ota package exceeds 256MB limit"})
		return
	}
	rel, err := s.ota.CreateRelease(
		c.Request.Context(),
		strings.TrimSpace(c.PostForm("artifact_type")),
		version,
		strings.TrimSpace(c.PostForm("arch")),
		strings.TrimSpace(c.PostForm("min_compatible_version")),
		data,
	)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusCreated, rel)
}

func (s *Server) handleRolloutOta(c *gin.Context) {
	releaseID, err := uuid.Parse(c.Param("release_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid release_id"})
		return
	}
	var req struct {
		DeviceIDs []uuid.UUID `json:"device_ids" binding:"required"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	tasks, err := s.ota.Rollout(c.Request.Context(), releaseID, req.DeviceIDs)
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, tasks)
}

func (s *Server) handleListOtaTasks(c *gin.Context) {
	list, err := s.ota.ListTasks(c.Request.Context())
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, list)
}

func (s *Server) handleEdgeOtaManifest(c *gin.Context) {
	releaseID, err := uuid.Parse(c.Param("release_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid release_id"})
		return
	}
	var taskUUID *uuid.UUID
	if raw := c.Query("task_uuid"); raw != "" {
		if id, err := uuid.Parse(raw); err == nil {
			taskUUID = &id
		}
	}
	m, err := s.ota.GetManifest(c.Request.Context(), releaseID, taskUUID)
	if errors.Is(err, pgx.ErrNoRows) {
		c.JSON(http.StatusNotFound, gin.H{"detail": "release not found"})
		return
	}
	if err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, m)
}

func (s *Server) handleEdgeOtaFile(c *gin.Context) {
	releaseID, err := uuid.Parse(c.Param("release_id"))
	if err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": "invalid release_id"})
		return
	}
	filePath, err := s.ota.GetArtifactPath(c.Request.Context(), releaseID)
	if err != nil {
		c.Status(http.StatusNotFound)
		return
	}
	c.File(filePath)
}

func (s *Server) handleEdgeOtaReport(c *gin.Context) {
	auth := c.MustGet("deviceAuth").(service.DeviceAuth)
	var req struct {
		TaskUUID  uuid.UUID `json:"task_uuid" binding:"required"`
		ReleaseID uuid.UUID `json:"release_id"`
		Status    string    `json:"status" binding:"required"`
		ToVersion string    `json:"to_version"`
		ErrorMsg  string    `json:"error_msg"`
	}
	if err := c.ShouldBindJSON(&req); err != nil {
		c.JSON(http.StatusBadRequest, gin.H{"detail": err.Error()})
		return
	}
	if err := s.ota.ReportStatus(c.Request.Context(), auth, req.TaskUUID, req.ReleaseID, req.Status, req.ToVersion, req.ErrorMsg); err != nil {
		c.JSON(http.StatusInternalServerError, gin.H{"detail": err.Error()})
		return
	}
	c.JSON(http.StatusOK, gin.H{"recorded": true})
}
