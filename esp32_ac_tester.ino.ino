#include <WiFi.h>
#include <WebServer.h>
#include <ESP32Servo.h>

const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

WebServer server(80);

Servo servoLeads;  // Servo 1: pushes/pulls leads
Servo servoSwitch; // Servo 2: presses switch ON / returns OFF
Servo servoKnob;   // Servo 3 (MG995): rotates multimeter dial to AC V~

const int PIN_LEADS  = 18;
const int PIN_SWITCH = 19;
const int PIN_KNOB   = 21;

// Calibrate these angles to your physical linkage
const int LEADS_OUT_ANGLE = 0;
const int LEADS_IN_ANGLE  = 110;

const int SWITCH_IDLE_ANGLE  = 90;
const int SWITCH_PRESS_ANGLE = 30;  // Front/back stick motion

const int KNOB_OFF_ANGLE = 0;
const int KNOB_ACV_ANGLE = 135; // 220V ACV position on MG995

int targetLeads = LEADS_OUT_ANGLE,  currentLeads = LEADS_OUT_ANGLE;
int targetSwitch = SWITCH_IDLE_ANGLE, currentSwitch = SWITCH_IDLE_ANGLE;
int targetKnob = KNOB_OFF_ANGLE,    currentKnob = KNOB_OFF_ANGLE;

// Auto-sequence state for RESET (Switch OFF -> Knob OFF -> Leads OUT)
enum ResetStage { RESET_NONE, RESET_SWITCH_OFF, RESET_KNOB_OFF, RESET_LEADS_OUT };
ResetStage resetStage = RESET_NONE;
unsigned long stageWaitUntil = 0;

unsigned long lastStepMs = 0;
const unsigned long STEP_INTERVAL_MS = 18;

void handleStep() {
  int step = server.hasArg("n") ? server.arg("n").toInt() : 0;
  resetStage = RESET_NONE;

  if (step == 1) {
    targetLeads = LEADS_IN_ANGLE;
  } else if (step == 2) {
    targetLeads = LEADS_IN_ANGLE;
    targetSwitch = SWITCH_PRESS_ANGLE;
  } else if (step == 3) {
    targetLeads = LEADS_IN_ANGLE;
    targetSwitch = SWITCH_IDLE_ANGLE; // Stick returns after toggling switch
    targetKnob = KNOB_ACV_ANGLE;
  } else {
    server.send(400, "text/plain", "Invalid step");
    return;
  }
  server.send(200, "text/plain", "OK");
}

void handleReset() {
  // Ordered safe teardown matching the video: Switch OFF -> Knob OFF -> Leads OUT
  targetSwitch = SWITCH_IDLE_ANGLE;
  resetStage = RESET_SWITCH_OFF;
  server.send(200, "text/plain", "RESET_STARTED");
}

void handleManual() {
  resetStage = RESET_NONE;
  if (server.hasArg("leads"))  targetLeads  = constrain(server.arg("leads").toInt(), 0, 180);
  if (server.hasArg("switch")) targetSwitch = constrain(server.arg("switch").toInt(), 0, 180);
  if (server.hasArg("knob"))   targetKnob   = constrain(server.arg("knob").toInt(), 0, 180);
  server.send(200, "text/plain", "OK");
}

void handleStatus() {
  String json = "{\"leads\":" + String(currentLeads) +
                ",\"switch\":" + String(currentSwitch) +
                ",\"knob\":" + String(currentKnob) +
                ",\"resetStage\":" + String((int)resetStage) + "}";
  server.send(200, "application/json", json);
}

int stepToward(int current, int target) {
  if (current < target) return current + 1;
  if (current > target) return current - 1;
  return current;
}

void setup() {
  Serial.begin(115200);

  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);

  servoLeads.setPeriodHertz(50);
  servoSwitch.setPeriodHertz(50);
  servoKnob.setPeriodHertz(50);

  servoLeads.attach(PIN_LEADS, 500, 2400);
  servoSwitch.attach(PIN_SWITCH, 500, 2400);
  servoKnob.attach(PIN_KNOB, 500, 2400);

  servoLeads.write(currentLeads);
  servoSwitch.write(currentSwitch);
  servoKnob.write(currentKnob);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(400);
  }
  Serial.print("ESP32 IP: ");
  Serial.println(WiFi.localIP());

  server.on("/step", handleStep);
  server.on("/reset", handleReset);
  server.on("/manual", handleManual);
  server.on("/status", handleStatus);
  server.begin();
}

void loop() {
  server.handleClient();
  unsigned long now = millis();

  if (now - lastStepMs >= STEP_INTERVAL_MS) {
    lastStepMs = now;

    int nextLeads  = stepToward(currentLeads, targetLeads);
    int nextSwitch = stepToward(currentSwitch, targetSwitch);
    int nextKnob   = stepToward(currentKnob, targetKnob);

    if (nextLeads != currentLeads)   { currentLeads = nextLeads;   servoLeads.write(currentLeads); }
    if (nextSwitch != currentSwitch) { currentSwitch = nextSwitch; servoSwitch.write(currentSwitch); }
    if (nextKnob != currentKnob)     { currentKnob = nextKnob;     servoKnob.write(currentKnob); }

    // Advance ordered RESET sequence once each stage settles
    if (resetStage == RESET_SWITCH_OFF && currentSwitch == targetSwitch) {
      if (stageWaitUntil == 0) stageWaitUntil = now + 300;
      else if (now >= stageWaitUntil) {
        stageWaitUntil = 0;
        targetKnob = KNOB_OFF_ANGLE;
        resetStage = RESET_KNOB_OFF;
      }
    } else if (resetStage == RESET_KNOB_OFF && currentKnob == targetKnob) {
      if (stageWaitUntil == 0) stageWaitUntil = now + 300;
      else if (now >= stageWaitUntil) {
        stageWaitUntil = 0;
        targetLeads = LEADS_OUT_ANGLE;
        resetStage = RESET_LEADS_OUT;
      }
    } else if (resetStage == RESET_LEADS_OUT && currentLeads == targetLeads) {
      resetStage = RESET_NONE;
    }
  }
}
