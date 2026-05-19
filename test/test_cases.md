# Test Cases — IoT Weather Station

Formal verification test cases executed to confirm correct operation of the weather station system.

---

## Test Case 1 — Averaging of Weather Data

| Field | Detail |
|-------|--------|
| **ID** | TC-01 |
| **Component** | `readAverageAnalog()` function |
| **Objective** | Verify that averaging stabilises noisy ADC readings from the sound sensor |

**Configuration:**
- Sample size: 10
- Delay between samples: 100 ms
- Sensor: DFRobot Gravity Analog Sound Sensor (DFR0034)

**Expected Result:** Averaged output should be stable and representative of the environment noise level.

**Results:**

| Environment | Raw ADC Range | Averaged Output |
|-------------|--------------|-----------------|
| Quiet room | 0 – 50 | Stable ~5–10 |
| Loud environment | 100 – 500 | Stable ~300 |

**Status:** ✅ PASS

---

## Test Case 2 — MQTT Message Sending Frequency & Wind Speed Accuracy

| Field | Detail |
|-------|--------|
| **ID** | TC-02 |
| **Component** | `timerISR()`, `publishData()`, `connectMQTT()` |
| **Objective** | Verify frequency measurement accuracy and MQTT broker connectivity |

**Configuration:**
- Signal generator used to simulate anemometer output
- Amplitude: 2.5 V (peak-to-peak), Offset: 1.25 V
- Frequency range tested: 1 Hz – 50 kHz
- Manual verification: `U = -0.24 + F × 0.699`

**Expected Result:** Wind speed output matches manual calculation. MQTT connection established and test message received by broker.

**Results:**
- All tested frequencies produced wind speed values matching the transfer function within acceptable tolerance
- MQTT broker acknowledged test message: `"This is EMDB Group!"`
- IP address successfully retrieved via DHCP and displayed on LCD

**Status:** ✅ PASS

---

## Test Case 3 — End-to-End Data Transfer to Cloud Database

| Field | Detail |
|-------|--------|
| **ID** | TC-03 |
| **Component** | Full system pipeline |
| **Objective** | Confirm sensor data reaches the remote SQL database and is retrievable via REST API |

**API Endpoints Tested:**

```
GET /v1/weather/latest/EMB_windSpeed
GET /v1/weather/latest/EMB_sound
GET /v1/weather/history/EMB_windSpeed
GET /v1/weather/history/EMB_sound
```

**Expected Result:** Both latest and historical endpoints return valid JSON with sensor values and timestamps.

**Results:**
- Latest endpoints returned correct current readings with timestamps ✅
- Historical endpoints returned arrays of past measurements ✅
- Data confirmed to be stored persistently in cloud database ✅

**Status:** ✅ PASS
