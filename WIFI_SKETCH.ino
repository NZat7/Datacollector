#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>

const char* ssid = "YOUR_SSID";       // Replace with your network name
const char* password = "YOUR_PASSWORD"; // Replace with your network password

ESP8266WebServer server(80);

void handleRoot() {
  String html = "<!DOCTYPE html><html><head>";
  html += "<meta charset='UTF-8'><title>DACO CONTROL</title>";
  html += "<style>";
  html += "body { background-color: #ffffff; color: #000000; font-family: 'Courier New', Courier, monospace; text-align: center; margin-top: 50px; }";
  html += "canvas { border: 1px solid #000000; background-color: #ffffff; margin-top: 20px; }";
  html += ".box { margin: 15px; }";
  html += "input[type='text'] { font-family: 'Courier New', Courier, monospace; padding: 5px; font-size: 16px; }";
  html += "input[type='submit'] { font-family: 'Courier New', Courier, monospace; padding: 6px 12px; font-size: 16px; cursor: pointer; }";
  html += "</style></head><body>";
  
  html += "<h2>DACO CONTROL</h2>";
  html += "<form action='/run' method='POST'>";
  html += "<div class='box'>Sequence: <input type='text' id='seqInput' name='seq' oninput='updatePath()' autocomplete='off'>";
  html += "<input type='submit' value='Send'></div></form>";
  
  html += "<div class='box' style='font-size: 14px;'><strong>Commands:</strong> 0 = Forward, 1 = Turn Right, 2 = Turn Left, 3 = Backward, 4 = Collect Soil Data</div>";
  html += "<div class='box'><canvas id='pathCanvas' width='600' height='600'></canvas></div>";
  
  html += "<script>";
  html += "function updatePath() {";
  html += "  const canvas = document.getElementById('pathCanvas');";
  html += "  const ctx = canvas.getContext('2d');";
  html += "  const inputVal = document.getElementById('seqInput').value;";
  html += "  ctx.clearRect(0, 0, canvas.width, canvas.height);";
  html += "  let x = canvas.width / 2; let y = canvas.height / 2; let angle = 0; const stepLength = 30;";
  html += "  const points = [{ x, y }]; const collectionPoints = [];";
  html += "  for (let i = 0; i < inputVal.length; i++) {";
  html += "    let char = inputVal[i];";
  html += "    if (char === '1') { angle += 90; }";
  html += "    else if (char === '2') { angle -= 90; }";
  html += "    else if (char === '4') { collectionPoints.push({ x, y }); }";
  html += "    else if (char === '0' || char === '3') {";
  html += "      let rad = (angle - 90) * (Math.PI / 180);";
  html += "      let dx = Math.cos(rad) * stepLength; let dy = Math.sin(rad) * stepLength;";
  html += "      if (char === '0') { x += dx; y += dy; } else if (char === '3') { x -= dx; y -= dy; }";
  html += "      points.push({ x, y });";
  html += "    }";
  html += "  }";
  html += "  ctx.fillStyle = 'black'; ctx.fillRect(points[0].x - 3, points[0].y - 3, 6, 6);";
  html += "  ctx.strokeStyle = 'black'; ctx.lineWidth = 3; ctx.beginPath(); ctx.moveTo(points[0].x, points[0].y);";
  html += "  for (let i = 1; i < points.length; i++) { ctx.lineTo(points[i].x, points[i].y); }";
  html += "  ctx.stroke();";
  html += "  ctx.fillStyle = 'red'; for (let pt of collectionPoints) { ctx.fillRect(pt.x - 4, pt.y - 4, 8, 8); }";
  html += "  ctx.fillStyle = 'black'; ctx.fillRect(x - 4, y - 4, 8, 8);";
  html += "}";
  html += "</script></body></html>";

  server.send(200, "text/html", html);
}

void handleRun() {
  if (server.hasArg("seq")) {
    String sequence = server.arg("seq");
    Serial.println(sequence); // Prints sequence directly to Serial monitor
    server.send(200, "text/html", "<html><body style='font-family: monospace; text-align: center; margin-top: 50px;'><h3>Sequence sent: " + sequence + "</h3><br><a href='/'>Back to Control</a></body></html>");
  } else {
    server.send(400, "text/plain", "Bad Request");
  }
}

void setup() {
  Serial.begin(9600);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
  }
  
  server.on("/", handleRoot);
  server.on("/run", HTTP_POST, handleRun);
  server.begin();
}

void loop() {
  server.handleClient();
}
