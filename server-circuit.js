const express = require("express");
const path = require("path");

const app = express();
const PORT = process.env.PORT || 3000;

// Set your ESP32's local IP (or tunnel/remote host if forwarded)
const ESP32_IP = process.env.ESP32_IP || "192.168.242.183";

app.use(express.json());
app.use(express.static(path.join(__dirname, "public")));
app.get("/", (req, res) => res.sendFile(path.join(__dirname, "public", "index.html")));

let state = {
  lead1: 0,
  lead2: 0,
  switchAngle: 0,
  esp32Reachable: false,
  lastError: null
};

async function forwardToEsp32(espPath) {
  const url = `http://${ESP32_IP}${espPath}`;
  try {
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 1500);
    const res = await fetch(url, { signal: controller.signal });
    clearTimeout(timeout);

    if (!res.ok) {
      throw new Error(`ESP32 responded with HTTP ${res.status}`);
    }
    state.esp32Reachable = true;
    state.lastError = null;
  } catch (err) {
    state.esp32Reachable = false;
    state.lastError = err.message;
  }
}

app.get("/api/state", (req, res) => {
  res.json(state);
});

app.post("/api/lead1", async (req, res) => {
  const angle = Math.min(180, Math.max(0, Number(req.body.angle ?? 0)));
  if (Number.isNaN(angle)) return res.status(400).json({ error: "Invalid angle" });

  state.lead1 = angle;
  await forwardToEsp32(`/lead1?angle=${angle}`);
  res.json(state);
});

app.post("/api/lead2", async (req, res) => {
  const angle = Math.min(180, Math.max(0, Number(req.body.angle ?? 0)));
  if (Number.isNaN(angle)) return res.status(400).json({ error: "Invalid angle" });

  state.lead2 = angle;
  await forwardToEsp32(`/lead2?angle=${angle}`);
  res.json(state);
});

app.post("/api/switch", async (req, res) => {
  const raw = Number(req.body.angle);
  const angle = raw === 90 ? 90 : 0;

  state.switchAngle = angle;
  await forwardToEsp32(`/switch?angle=${angle}`);
  res.json(state);
});

app.listen(PORT, () => {
  console.log(`JavaScript backend running at http://localhost:${PORT}`);
  console.log(`Forwarding servo commands to ESP32 at http://${ESP32_IP}`);
});
