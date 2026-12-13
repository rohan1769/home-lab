# Home Network Intelligence Lab

A self-hosted, Dockerized home network observability stack running on Linux (CachyOS / Arch) paired with an **ESP32-WROOM-32** Wi-Fi telemetry sensor. 

This lab provides network-wide DNS filtering, LAN device discovery, WAN latency/packet-loss tracking, live 2.4 GHz Wi-Fi signal & channel congestion monitoring, and real-time push notifications via `ntfy`.

---

## Architecture

```mermaid
flowchart TD
    P[Mobile Phone<br/>LAN + Remote via Tailscale<br/>ntfy Push Alerts]
    LAN[LAN Clients]
    ESP[ESP32-WROOM-32<br/>2.4 GHz Wi-Fi Sensor]
    R[Home Router / Gateway]
    A[AdGuard Home<br/>DNS :53 / UI :8080]
    WYL[WatchYourLAN<br/>ARP Scanner / UI :8840]
    TG[Telegraf<br/>Ping + DNS + HTTP + MQTT]
    MQ[Mosquitto MQTT<br/>:1883 Auth]
    IDB[InfluxDB v2<br/>:8086]
    GF[Grafana<br/>:3001 Dashboards & Alerts]
    NTFY[ntfy.sh<br/>Push Notification Relay]

    LAN -->|DHCP DNS| R
    R -->|Advertises Host IP| A
    P -.->|Remote DNS via Tailscale| A
    WYL -->|ARP Scan & Presence| IDB
    WYL -->|Unknown Device Shoutrrr| NTFY
    ESP -->|MQTT JSON Telemetry| MQ
    MQ -->|homelab/esp32/#| TG
    TG -->|Polls Stats & Latency| A
    TG -->|Pings Router & WAN| R
    TG -->|Writes Metrics| IDB
    GF -->|Flux Queries| IDB
    GF -->|Webhook ?template=grafana| NTFY
    NTFY -->|Push Alerts| P
```

---

## Tech Stack

| Component | Role | Default Port(s) |
| :--- | :--- | :--- |
| **AdGuard Home** | Network-wide DNS ad-blocking & query logging | `53` (DNS), `8080` (Web UI) |
| **InfluxDB v2** | Time-series database (`network_metrics` bucket) | `8086` |
| **Grafana** | Real-time dashboards & threshold alerting | `3001` |
| **Telegraf** | Metrics collector (Ping, DNS, AdGuard API, MQTT) | Internal |
| **Eclipse Mosquitto** | Authenticated MQTT broker for IoT telemetry | `1883` |
| **WatchYourLAN** | Lightweight ARP scanner & unknown-device detector | `8840` (`host` network) |
| **ESP32-WROOM-32** | Publishes 2.4 GHz RSSI & channel congestion via MQTT | N/A (Wi-Fi) |
| **Tailscale** | Zero-config Mesh VPN for secure remote access & DNS | `tailscale0` |
| **ntfy** | Instant push notifications to Android/iOS | HTTPS Webhook |

---

## Repository Structure

```text
home-lab/
├── adguard/                     # AdGuard Home compose config (work/ & conf/ gitignored)
├── discovery/                   # WatchYourLAN compose config (data/ gitignored)
├── monitoring/
│   ├── compose.yaml             # InfluxDB, Grafana, Telegraf, Mosquitto
│   ├── .env                     # [Create locally] Secrets & tokens (gitignored)
│   ├── mosquitto/config/
│   │   ├── mosquitto.conf       # MQTT broker config (allow_anonymous false)
│   │   └── passwd               # [Create locally] Hashed MQTT credentials (gitignored)
│   └── telegraf/
│       └── telegraf.conf        # Ping, DNS, AdGuard HTTP, and MQTT inputs
└── esp32-wifi-sensor/
    ├── platformio.ini           # PlatformIO config (espressif32@6.9.0)
    ├── include/
    │   └── secrets.h            # [Create locally] Wi-Fi & MQTT credentials (gitignored)
    └── src/
        └── main.cpp             # ESP32 Wi-Fi scanner & MQTT publisher
```

---

## Prerequisites

* **Host Machine:** Always-on Linux PC or mini-server with a static LAN IP (reserved via router DHCP).
* **Software:** Docker & Docker Compose (`docker compose`).
* **Hardware (Optional for Phase 5):** ESP32-WROOM-32 board + USB data cable + [PlatformIO Core](https://platformio.org/) (`pio`).
* **Alerting (Optional for Phase 6):** Free **ntfy** app on Android/iOS.

---

## Quick Start Guide

### 1. Clone the Repository

```bash
git clone https://github.com/<YOUR_USERNAME>/<YOUR_REPO_NAME>.git
cd <YOUR_REPO_NAME>
```

> **Note:** Update the hardcoded LAN IP (`192.168.x.x`) and Tailscale IP (`100.x.x.x`) bindings in the `compose.yaml` files and `telegraf.conf` to match your own host's IP addresses.

---

### 2. Configure Monitoring Secrets & Permissions

Create `monitoring/.env` with your own strong passwords and tokens (this file is gitignored):

```env
# InfluxDB v2
INFLUXDB_USER=admin
INFLUXDB_PASS=your_strong_influx_password
INFLUXDB_ORG=home-lab
INFLUXDB_BUCKET=network_metrics
INFLUXDB_TOKEN=your_generated_influx_api_token

# Grafana
GRAFANA_USER=admin
GRAFANA_PASS=your_strong_grafana_password

# AdGuard Home API (for Telegraf stats polling)
ADGUARD_USER=your_adguard_username
ADGUARD_PASS=your_adguard_password

# Mosquitto MQTT (for Telegraf consumer & ESP32)
MQTT_USER=esp32_sensor
MQTT_PASS=your_strong_mqtt_password
```

Lock down `.env` and create the required data directories with proper container ownership:

```bash
cd monitoring
chmod 600 .env
mkdir -p grafana/data mosquitto/data mosquitto/log influxdb/data influxdb/config
sudo chown -R 472:472 grafana/data
sudo chown -R 1883:1883 mosquitto/data mosquitto/log
```

Create the Mosquitto password file for `esp32_sensor`:

```bash
docker run --rm -v "$PWD/mosquitto/config:/mosquitto/config" eclipse-mosquitto:2 \
  mosquitto_passwd -b -c /mosquitto/config/passwd esp32_sensor "your_strong_mqtt_password"

sudo chown 1883:1883 mosquitto/config/passwd
sudo chmod 600 mosquitto/config/passwd
```

---

### 3. Deploy the Docker Stacks

Start each stack independently:

```bash
# 1. Core Monitoring (InfluxDB, Grafana, Telegraf, Mosquitto)
cd monitoring && docker compose up -d

# 2. LAN Device Discovery (WatchYourLAN)
# Note: Verify your Ethernet interface name (e.g., eth0, eno1) in discovery/compose.yaml
cd ../discovery && docker compose up -d

# 3. DNS Filtering (AdGuard Home)
# Note: Ensure port 53 is free on your host LAN IP before starting
cd ../adguard && docker compose up -d
```

Verify all containers are running:

```bash
docker ps
```

---

### 4. Connect WatchYourLAN & Grafana to InfluxDB

1. **WatchYourLAN (`http://<HOST_LAN_IP>:8840`):**
   * Go to **Config → InfluxDB2**, enable it, and enter `http://<HOST_LAN_IP>:8086`, Org `home-lab`, Bucket `network_metrics`, and your `INFLUXDB_TOKEN`.
   * Mark your household devices as **Known** on the Home tab.
2. **Grafana (`http://<HOST_LAN_IP>:3001`):**
   * Go to **Connections → Data sources → Add data source → InfluxDB**.
   * Set Query Language to **Flux**, URL to `http://lab-influxdb:8086`, Organization to `home-lab`, Default Bucket to `network_metrics`, and paste your `INFLUXDB_TOKEN`.
   * Click **Save & test**.

---

### 5. Flash the ESP32 Wi-Fi Sensor (Optional)

1. Create `esp32-wifi-sensor/include/secrets.h` (gitignored):
   ```cpp
   #pragma once
   const char* WIFI_SSID = "YOUR_2.4GHZ_WIFI_SSID";
   const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";
   const char* MQTT_PASS = "your_strong_mqtt_password";
   ```
2. Update `MQTT_HOST` in `esp32-wifi-sensor/src/main.cpp` to your host's LAN IP.
3. Plug in your ESP32-WROOM-32 via USB and flash using PlatformIO:
   ```bash
   cd esp32-wifi-sensor
   pio run -t upload && pio device monitor
   ```
   *(On Linux, ensure your user is in the `uucp` or `dialout` group for `/dev/ttyUSB0` access.)*

Once flashed, the ESP32 publishes JSON telemetry (`rssi`, `channel`, `nearby_aps`, `same_channel_aps`, `free_heap`, `uptime_s`) to `homelab/esp32/wifi` every 30 seconds and can be moved to any 5V USB wall charger.

---

### 6. Set Up Push Alerts with `ntfy`

1. Install the **ntfy** app on your phone and subscribe to a private, randomized topic name (e.g., `homelab-alerts-x9k2p7`).
2. **Grafana Alerts:**
   * Go to **Alerting → Contact points → Add contact point**.
   * Choose **Webhook** and set the URL to:
     ```text
     https://ntfy.sh/<YOUR_PRIVATE_TOPIC>?template=grafana
     ```
     *(The `?template=grafana` parameter formats Grafana's JSON payload into clean, readable push notifications.)*
   * Set this contact point as your **Default policy** and create alert rules for WAN packet loss (`> 20%`), high latency (`> 100ms`), and weak/offline ESP32 RSSI (`< -75 dBm` or No Data).
3. **WatchYourLAN Unknown Device Alerts:**
   * In WatchYourLAN **Config**, set **Shoutrrr URL** to:
     ```text
     ntfy://ntfy.sh/<YOUR_PRIVATE_TOPIC>
     ```

---

## Security Practices

* **No Public Port Forwarding:** All services are bound strictly to the local LAN IP and/or Tailscale interface (`tailscale0`).
* **Secret Isolation:** All `.env` files, Mosquitto password hashes, WatchYourLAN runtime configs, AdGuard configs, and ESP32 `secrets.h` are excluded via `.gitignore`.
* **Authenticated MQTT:** Anonymous connections are disabled in `mosquitto.conf`.
* **Host Firewall:** UFW restricts `8840/tcp` (WatchYourLAN) to the local subnet and `tailscale0`.
## Importing the Grafana Dashboard

A pre-configured dashboard (`dashboards/home-network-intelligence.json`) is included so you can visualize all metrics immediately after bringing up the stack.

1. Open Grafana (`http://<HOST_IP>:3001`) and sign in.
2. In the left sidebar, go to **Dashboards -> New -> Import**.
3. Click **Upload dashboard JSON file** and select `dashboards/home-network-intelligence.json`.
4. Select your configured **InfluxDB** data source when prompted.
5. Click **Import** to load the **Home Network Intelligence** dashboard.
