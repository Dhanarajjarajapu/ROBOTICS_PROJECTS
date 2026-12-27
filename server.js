const express = require("express");
const http = require("http");
const path = require("path");
const { WebSocketServer } = require("ws");

const app = express();
const server = http.createServer(app);
const wss = new WebSocketServer({ server });

const PORT = process.env.PORT || 3000;
const ESP32_IP = process.env.ESP32_IP || "192.168.1.50";

app.use(express.json());
app.use(express.static(path.join(__dirname, "public")));

let state = {
  step: "IDLE",
  statusText: "Ready. Press Step 1.",
  measuring: false,
  esp32Online: false
};

function broadcast(payload) {
  const msg = JSON.stringify(payload);
  wss.clients.forEach((client) => {
    if (client.readyState === 1) client.send(msg);
  });
}

async function callEsp32(endpoint) {
  try {
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), 1500);
    const res = await fetch(`http://${ESP32_IP}${endpoint}`, { signal: controller.signal });
    clearTimeout(timer);
    state.esp32Online = res.ok;
  } catch {
    state.esp32Online = false;
  }
}

app.post("/api/step/:n", async (req, res) => {
  const n = Number(req.params.n);
  if (![1, 2, 3].includes(n)) return res.status(400).json({ error: "Step must be 1, 2, or 3" });

  await callEsp32(`/step?n=${n}`);

  if (n === 1) {
    state.step = "STEP_1";
    state.measuring = false;
    state.statusText = "Servo is pushing the leads into the socket... Leads are in. Press Step 2.";
  } else if (n === 2) {
    state.step = "STEP_2";
    state.measuring = false;
    state.statusText = "Rod is pressing the switch... Socket is ON. Press Step 3.";
  } else if (n === 3) {
    state.step = "STEP_3";
    state.measuring = true;
    state.statusText = "Turning the knob to AC volts (V~)... Measuring AC voltage!";
  }

  broadcast(state);
  res.json(state);
});

app.post("/api/reset", async (req, res) => {
  await callEsp32("/reset");
  state.step = "RESET";
  state.measuring = false;
  state.statusText = "Top rod switching socket OFF... Pulling the leads out.";
  broadcast(state);
  res.json(state);
});

app.post("/api/manual", async (req, res) => {
  const params = new URLSearchParams();
  for (const key of ["leads", "switch", "knob"]) {
    if (req.body[key] !== undefined) {
      params.set(key, String(Math.max(0, Math.min(180, Number(req.body[key])))));
    }
  }
  await callEsp32(`/manual?${params.toString()}`);
  broadcast({ ...state, manual: req.body });
  res.json({ ok: true, manual: req.body });
});

wss.on("connection", (ws) => {
  ws.send(JSON.stringify(state));
});

server.listen(PORT, () => {
  console.log(`Server: http://localhost:${PORT} -> ESP32: http://${ESP32_IP}`);
});
