#ifndef SERVER_H
#define SERVER_H

#include <WiFi.h>

// External linkages to safely manipulate variables in main.cpp without editing it
extern float targetAngle;
extern float Kp;
extern float Ki;
extern float Kd;

namespace control_server {

    WiFiServer server(80);

    // Standard HTML Webpage string stored in Flash Memory (PROGMEM)
    const char index_html[] PROGMEM = R"rawliteral(
		<!DOCTYPE html>
		<html lang="en">
		<head>
			<meta charset="UTF-8">
			<meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
			<title>Robot Controller</title>
			<style>
				:root {
					--bg: #ffffff;
					--fg: #111111;
					--muted: #999999;
					--line: #e5e5e5;
					--accent: #111111;
					--danger: #e53935;
				}
				* {
					margin: 0;
					padding: 0;
					box-sizing: border-box;
					-webkit-tap-highlight-color: transparent;
				}
				html, body {
					height: 100%;
					font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Helvetica, Arial, sans-serif;
					background: var(--bg);
					color: var(--fg);
					overflow: hidden;
					touch-action: none;
				}
				.container {
					height: 100%;
					display: flex;
					flex-direction: column;
					align-items: center;
					justify-content: space-between;
					padding: 32px 24px 42px;
				}
				header { text-align: center; }
				h1 {
					font-size: 1.25rem;
					font-weight: 600;
					letter-spacing: -0.02em;
				}
				.status {
					font-size: 0.75rem;
					color: var(--muted);
					margin-top: 6px;
				}
				.status.ok { color: #16a34a; }
				.status.err { color: var(--danger); }
				.pad {
					position: relative;
					width: 240px;
					height: 240px;
				}
				.btn {
					position: absolute;
					width: 72px;
					height: 72px;
					border: 1px solid var(--line);
					border-radius: 50%;
					background: var(--bg);
					display: flex;
					align-items: center;
					justify-content: center;
					font-size: 1.5rem;
					color: var(--fg);
					cursor: pointer;
					transition: transform 0.08s ease, background 0.1s ease, color 0.1s ease;
					user-select: none;
				}
				.btn:active, .btn.active {
					background: var(--accent);
					color: var(--bg);
					transform: scale(0.94);
				}
				.btn svg {
					width: 26px;
					height: 26px;
					pointer-events: none;
				}
				.btn.up    { top: 0; left: 50%; transform: translateX(-50%); }
				.btn.down  { bottom: 0; left: 50%; transform: translateX(-50%); }
				.btn.left  { top: 50%; left: 0; transform: translateY(-50%); }
				.btn.right { top: 50%; right: 0; transform: translateY(-50%); }

				.btn.up:active, .btn.up.active,
				.btn.down:active, .btn.down.active { transform: translateX(-50%) scale(0.94); }
				.btn.left:active, .btn.left.active,
				.btn.right:active, .btn.right.active { transform: translateY(-50%) scale(0.94); }

				.danger {
					width: 100%;
					max-width: 280px;
					height: 64px;
					border: none;
					border-radius: 999px;
					background: var(--danger);
					color: #fff;
					font-size: 1rem;
					font-weight: 600;
					letter-spacing: 0.02em;
					cursor: pointer;
					transition: transform 0.08s ease, filter 0.1s ease;
					user-select: none;
				}
				.danger:active {
					transform: scale(0.96);
					filter: brightness(0.92);
				}
				footer {
					font-size: 0.65rem;
					color: var(--muted);
					text-transform: uppercase;
					letter-spacing: 0.08em;
				}
			</style>
		</head>
		<body>
			<div class="container">
				<header>
					<h1>Self-Balancing Robot</h1>
					<div id="status" class="status">Connecting...</div>
				</header>

				<div class="pad">
					<div class="btn up" data-cmd="forward" aria-label="Forward">
						<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round"><path d="M12 19V5M5 12l7-7 7 7"/></svg>
					</div>
					<div class="btn left" data-cmd="left" aria-label="Left">
						<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round"><path d="M19 12H5M12 19l-7-7 7-7"/></svg>
					</div>
					<div class="btn right" data-cmd="right" aria-label="Right">
						<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round"><path d="M5 12h14M12 5l7 7-7 7"/></svg>
					</div>
					<div class="btn down" data-cmd="backward" aria-label="Backward">
						<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round"><path d="M12 5v14M5 12l7 7 7-7"/></svg>
					</div>
				</div>

				<button class="danger" id="balanceOff" aria-label="Turn off balancing">TURN OFF BALANCING</button>
				<footer>ESP32 Wi-Fi Controller</footer>
			</div>

			<script>
				let ws;
				const status = document.getElementById('status');

				function initWebSocket() {
					ws = new WebSocket(`ws://${window.location.hostname}/ws`);
					ws.onopen = () => { status.textContent = 'Connected'; status.className = 'status ok'; };
					ws.onclose = () => { 
						status.textContent = 'Disconnected. Retrying...'; 
						status.className = 'status err';
						setTimeout(initWebSocket, 2000);
					};
				}

				function send(cmd) {
					if (ws && ws.readyState === WebSocket.OPEN) {
						ws.send(cmd);
					}
				}

				function bindMove(btn) {
					const cmd = btn.dataset.cmd;
					const start = () => { btn.classList.add('active'); send(cmd); };
					const end = () => { btn.classList.remove('active'); send('stop'); };

					btn.addEventListener('pointerdown', (e) => { e.preventDefault(); start(); });
					btn.addEventListener('pointerup', (e) => { e.preventDefault(); end(); });
					btn.addEventListener('pointerleave', (e) => { if (btn.classList.contains('active')) end(); });
					btn.addEventListener('pointercancel', (e) => { if (btn.classList.contains('active')) end(); });
				}

				document.querySelectorAll('.btn').forEach(bindMove);
				document.getElementById('balanceOff').addEventListener('click', () => {
					if (confirm('Turn off self-balancing?')) send('balanceoff');
				});

				initWebSocket();
			</script>
		</body>
		</html>
		)rawliteral";

    void begin() {
        // Start Hotspot Access Point
        WiFi.softAP("BalancingRobot", "");
        Serial.print("Hotspot Active. Connect phone and go to: ");
        Serial.println(WiFi.softAPIP());
        
        server.begin();
    }

    // High-speed execution loop. Checked once every iteration of main.cpp loop
    void loop() {
        WiFiClient client = server.available(); // Check if a phone sent a request
        if (!client) return;                    // ZERO blocking: if no data, get out immediately!

        String request = client.readStringUntil('\r'); // Read incoming command
        client.flush();

        // High-speed string matching to handle movement intents
        if (request.indexOf("GET /forward") != -1) {
            targetAngle = -3.5; 
        } else if (request.indexOf("GET /backward") != -1) {
            targetAngle = 0.5;  
        } else if (request.indexOf("GET /stop") != -1) {
            targetAngle = -1.5; 
        } else if (request.indexOf("GET /balanceoff") != -1) {
            Kp = 0; Ki = 0; Kd = 0; 
        }

        // Return the HTML file to the phone
        client.println("HTTP/1.1 200 OK");
        client.println("Content-Type: text/html");
        client.println("Connection: close");
        client.println();
        client.print(index_html);
        client.stop();
    }
}

#endif // SERVER_H