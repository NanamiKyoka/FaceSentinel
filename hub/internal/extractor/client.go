package extractor

import (
	"bytes"
	"context"
	"encoding/json"
	"fmt"
	"io"
	"mime/multipart"
	"net/http"
	"strings"
	"time"
)

type Client struct {
	baseURL    string
	httpClient *http.Client
}

type HealthResponse struct {
	Status          string `json:"status"`
	DetectorReady   bool   `json:"detector_ready"`
	RecognizerReady bool   `json:"recognizer_ready"`
	LivenessReady   bool   `json:"liveness_ready"`
	ModelsDir       string `json:"models_dir"`
	ModelVersion    string `json:"model_version"`
}

type ExtractResult struct {
	OK           bool    `json:"ok"`
	ModelVersion string  `json:"model_version"`
	Dim          int     `json:"dim"`
	VectorB64    string  `json:"vector_b64"`
	DetScore     float64 `json:"det_score"`
	QualityScore float64 `json:"quality_score"`
	ErrorCode    string  `json:"error_code"`
	Detail       string  `json:"detail"`
}

func NewClient(baseURL string) *Client {
	return &Client{
		baseURL: strings.TrimRight(baseURL, "/"),
		httpClient: &http.Client{
			Timeout: 15 * time.Second,
		},
	}
}

func (c *Client) Health(ctx context.Context) (*HealthResponse, error) {
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, c.baseURL+"/health", nil)
	if err != nil {
		return nil, err
	}
	resp, err := c.httpClient.Do(req)
	if err != nil {
		return nil, err
	}
	defer resp.Body.Close()

	body, err := io.ReadAll(resp.Body)
	if err != nil {
		return nil, err
	}
	if resp.StatusCode != http.StatusOK {
		return nil, fmt.Errorf("extractor health status %d: %s", resp.StatusCode, string(body))
	}
	var out HealthResponse
	if err := json.Unmarshal(body, &out); err != nil {
		return nil, err
	}
	return &out, nil
}

func (c *Client) ExtractFeature(ctx context.Context, filename string, photoBytes []byte) (*ExtractResult, error) {
	var buf bytes.Buffer
	writer := multipart.NewWriter(&buf)
	part, err := writer.CreateFormFile("photo", filename)
	if err != nil {
		return nil, err
	}
	if _, err := part.Write(photoBytes); err != nil {
		return nil, err
	}
	if err := writer.Close(); err != nil {
		return nil, err
	}

	req, err := http.NewRequestWithContext(ctx, http.MethodPost, c.baseURL+"/internal/extract_feature", &buf)
	if err != nil {
		return nil, err
	}
	req.Header.Set("Content-Type", writer.FormDataContentType())

	resp, err := c.httpClient.Do(req)
	if err != nil {
		return nil, err
	}
	defer resp.Body.Close()

	body, err := io.ReadAll(resp.Body)
	if err != nil {
		return nil, err
	}
	var out ExtractResult
	if err := json.Unmarshal(body, &out); err != nil {
		return nil, fmt.Errorf("decode extractor response (status %d): %w", resp.StatusCode, err)
	}
	if resp.StatusCode != http.StatusOK || !out.OK {
		if out.Detail == "" {
			out.Detail = fmt.Sprintf("extractor failed with status %d", resp.StatusCode)
		}
		return &out, fmt.Errorf("%s: %s", out.ErrorCode, out.Detail)
	}
	return &out, nil
}
