#include <WiFi.h>
#include <WebServer.h>

#define BUZZER 23
#define SENSOR 22

WebServer server(80);

struct Medicine {
  String name;
  int interval;
  int tablets;
  int dose;
  int duration;
  unsigned long lastTime;
};

#define MAX_MED 5
Medicine meds[MAX_MED];
int medCount = 0;

// ===== HTML PAGE =====
const char* html = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title>Medicine Reminder</title>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <style>
    body { font-family: Arial; text-align: center; }
    input { margin: 5px; padding: 8px; width: 80%; }
    button { padding: 10px; background: #2196F3; color: white; border: none; }
  </style>
</head>
<body>

<h2>Medicine Reminder</h2>

<input id="name" placeholder="Medicine Name"><br>
<input id="interval" placeholder="Interval (sec)"><br>
<input id="tablets" placeholder="Total Tablets"><br>
<input id="dose" placeholder="Dose"><br>
<input id="duration" placeholder="Duration (sec)"><br>

<button onclick="addMed()">Add Medicine</button>

<h3>Status</h3>
<pre id="status">Loading...</pre>

<script>
let meds = [];
let alerted = {}; // track alerts per medicine

function addMed() {
  let name = document.getElementById("name").value;
  let interval = document.getElementById("interval").value;
  let tablets = document.getElementById("tablets").value;
  let dose = document.getElementById("dose").value;
  let duration = document.getElementById("duration").value;

  fetch(`/add?name=${name}&interval=${interval}&tablets=${tablets}&dose=${dose}&duration=${duration}`)
    .then(res => res.text())
    .then(data => alert(data));
}

function loadStatus() {
  fetch('/status')
    .then(res => res.text())
    .then(data => {

      if (data === "NONE") {
        document.getElementById("status").innerText = "No active medicines";
        meds = [];
        alerted = {};
        return;
      }

      let lines = data.trim().split("\n");

      meds = lines.map(line => {
        let [name, tablets, time] = line.split(",");
        return {
          name,
          tablets: parseInt(tablets),
          time: parseInt(time)
        };
      });

      // reset alerts when ESP updates time again
      meds.forEach(m => {
        if (m.time > 0) {
          alerted[m.name] = false;
        }
      });
    });
}

// ⏱️ Countdown every second
setInterval(() => {
  let output = "";

  meds.forEach(m => {

    // 🔔 trigger ONLY ONCE
    if (m.time === 0 && !alerted[m.name]) {
      alerted[m.name] = true;

      // non-blocking notification
      showToast(`⏰ ${m.name} - Time to take medicine!`);
    }

    output += `${m.name} | Tablets: ${m.tablets} | Time: ${m.time}s\n`;

    if (m.time > 0) m.time--;
  });

  document.getElementById("status").innerText = output;

}, 1000);

// 🔄 Sync every 3 sec (faster)
setInterval(loadStatus, 3000);


// 🔔 Custom popup (non-blocking)
function showToast(msg) {
  let toast = document.createElement("div");
  toast.innerText = msg;

  toast.style.position = "fixed";
  toast.style.bottom = "20px";
  toast.style.left = "50%";
  toast.style.transform = "translateX(-50%)";
  toast.style.background = "#333";
  toast.style.color = "#fff";
  toast.style.padding = "10px 20px";
  toast.style.borderRadius = "8px";
  toast.style.zIndex = "1000";

  document.body.appendChild(toast);

  setTimeout(() => {
    toast.remove();
  }, 3000);
}
</script>

</body>
</html>
)rawliteral";


// ===== SETUP =====
void setup() {
  Serial.begin(115200);

  pinMode(BUZZER, OUTPUT);
  pinMode(SENSOR, INPUT_PULLUP);

  WiFi.softAP("Medicine_Box", "12345678");
  Serial.println("WiFi Started");
  Serial.println(WiFi.softAPIP());

  // Serve UI
  server.on("/", []() {
    server.send(200, "text/html", html);
  });

  // Add medicine
  server.on("/add", []() {
    if (medCount >= MAX_MED) {
      server.send(200, "text/plain", "Limit reached");
      return;
    }

    meds[medCount].name = server.arg("name");
    meds[medCount].interval = server.arg("interval").toInt() * 1000;
    meds[medCount].tablets = server.arg("tablets").toInt();
    meds[medCount].dose = server.arg("dose").toInt();
    meds[medCount].duration = server.arg("duration").toInt();
    meds[medCount].lastTime = millis();

    medCount++;

    server.send(200, "text/plain", "Medicine Added");
  });

  // Status
  server.on("/status", []() {
    String data = "";

    for (int i = 0; i < medCount; i++) {
      if (meds[i].tablets > 0) {

        unsigned long elapsed = millis() - meds[i].lastTime;
        int remaining = (meds[i].interval - elapsed) / 1000;

        if (remaining < 0) remaining = 0;

        data += meds[i].name + "," + String(meds[i].tablets) + "," + String(remaining) + "\n";
      }
    }

    if (data == "") {
      data = "NONE";
    }

    server.send(200, "text/plain", data);
  });

  server.begin();
}


// ===== LOOP =====
void loop() {
  server.handleClient();

  for (int i = 0; i < medCount; i++) {
    if (meds[i].tablets <= 0) continue;

    if (millis() - meds[i].lastTime >= meds[i].interval) {

      Serial.println("Medicine Time: " + meds[i].name);

      bool taken = false;

      for (int j = 0; j < meds[i].duration * 10; j++) {
        if (digitalRead(SENSOR) == HIGH) {
          taken = true;
          break;
        }

        tone(BUZZER, 1000);
        delay(100);
      }

      noTone(BUZZER);

      if (taken) {
        meds[i].tablets -= meds[i].dose;
      }

      meds[i].lastTime = millis();
    }
  }
}
