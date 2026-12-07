package service

import "testing"

func TestParseClockMinutes(t *testing.T) {
	mins, formatted := parseClockMinutes("23:15", 23, 0)
	if mins != 23*60+15 || formatted != "23:15" {
		t.Fatalf("unexpected parse result: %d %s", mins, formatted)
	}
	mins, formatted = parseClockMinutes("invalid", 23, 0)
	if mins != 23*60 || formatted != "23:00" {
		t.Fatalf("unexpected fallback result: %d %s", mins, formatted)
	}
}

func TestBatchImportNormalizers(t *testing.T) {
	if normalizeHeader("\uFEFF学号") != "person_no" {
		t.Fatalf("expected BOM-stripped header to normalize to person_no")
	}
	if normalizeGender("男") != "M" || normalizeGender("女") != "F" {
		t.Fatalf("unexpected gender normalization")
	}
	if normalizePersonType("宿管") != "DORM_STAFF" {
		t.Fatalf("unexpected person_type normalization")
	}
}

func TestNormalizeCurfewPolicy(t *testing.T) {
	p := normalizeCurfewPolicy(CurfewPolicy{
		Enabled:         true,
		CurfewTime:      "bad",
		MorningTime:     "06:15",
		BlockExit:       true,
		AbsentThreshold: 99,
	})
	if p.CurfewTime != "23:00" || p.MorningTime != "06:15" || p.AbsentThreshold != 2 || !p.BlockExit || !p.Enabled {
		t.Fatalf("unexpected normalized policy: %+v", p)
	}
}
