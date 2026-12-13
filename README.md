# Cloud Computing Final Project: SenseCloud S16 (Fitness Gym)

## 1. Student Information
- Name: Das Yucca
- Student ID: 2026512819
- Scenario: S16
- Customer: Fitness Gym (the gym displays a humidex warning so members can adjust their workouts)

## 2. Architecture

```mermaid
flowchart LR
  W["Wokwi ESP32-S3 + DHT22"] -->|"MQTT s16-2026512819"| IOT["IoT Hub overobot-ioot"]
  IOT -->|"route to-archive"| BLOB["Storage dht24 / raw-telemetry"]
  IOT -->|"routes to-events, to-functions"| EH["Built-in events endpoint"]
  EH --> PT["Function processTelemetry"]
  PT --> COSMOS[("Cosmos DB iotdb / telemetry")]
  PT --> SR["SignalR sensecloud-signalrr, hub sensors"]
  COSMOS -->|"change feed"| BR["Function broadcastReading"]
  BR --> SR
  DASH["Dashboard"] -->|"POST /api/negotiate"| NEG["Function negotiate"]
  NEG --> SR
  SR -->|"newReading"| DASH
  DASH -->|"GET /api/readings"| GR["Function getReadings"]
  GR --> COSMOS
  IOT -->|"route RouteToEventGrid"| EG["Event Grid subscription hot-temp-to-logicapp"]
  EG -->|"filter: temperature above 30 and humidity above 65"| LA["Logic App hot-temp-alert1"]
  LA --> MAIL["Outlook email"]
  IOT -->|"metric d2c.telemetry.ingress.success"| MON["Azure Monitor alert s16-silent-device"]
  MON --> AG["Action group s16-silent-ag"]
  AG --> MAIL2["Email"]
```

## 3. Resource inventory

All resources are in resource group `overobot` and carry the tags `course=cloud-final`, `scenario=S16`.

| Resource name | Type | Tier / plan | Region | Tags |
|---|---|---|---|---|
| overobot-ioot | IoT Hub | F1 (Free) | UAE North | course=cloud-final, scenario=S16 |
| dht24 | Storage account (raw archive) | Standard LRS, StorageV2 | Indonesia Central | course=cloud-final, scenario=S16 |
| overobotb822 | Storage account (Function App) | Standard LRS | UAE North | course=cloud-final, scenario=S16 |
| overoboot-cosmos-db | Azure Cosmos DB account | Free tier | India South Central | course=cloud-final, scenario=S16 |
| Dht22Funcc | Function App | Consumption | UAE North | course=cloud-final, scenario=S16 |
| ASP-overobot-877f | App Service plan | Consumption (Dynamic) | UAE North | course=cloud-final, scenario=S16 |
| Dht22Funcc | Application Insights | Workspace-based | UAE North | course=cloud-final, scenario=S16 |
| sensecloud-signalrr | Azure SignalR Service | Free F1, Serverless | UAE North | course=cloud-final, scenario=S16 |
| hot-temp-alert1 | Logic App | Consumption | UAE North | course=cloud-final, scenario=S16 |
| outlook | API connection | Outlook.com connector | UAE North | course=cloud-final, scenario=S16 |
| s16-silent-ag | Action group | Azure Monitor | Global | course=cloud-final, scenario=S16 |
| s16-silent-device | Metric alert rule | Azure Monitor | Global | course=cloud-final, scenario=S16 |

## 4. Derived metric and status

Formula from the card (T in degrees C, RH in percent):

- e = 6.112 x 10^(7.5 x T / (237.7 + T)) x RH / 100
- humidex = T + 0.5555 x (e - 10), rounded to 2 decimals (Cosmos DB field `humidex`)

The rounded value selects the status (Cosmos DB field `status`): below 30 NO DISCOMFORT, 30 up to 40 SOME DISCOMFORT, 40 up to 46 GREAT DISCOMFORT, 46 or higher DANGEROUS. The code is in `functions/processTelemetry/index.js`.

| Temperature (C) | Humidity (%) | humidex | status | Email alert |
|---|---|---|---|---|
| 25 | 50 | 28.23 | NO DISCOMFORT | No |
| 32 | 70 | 44.89 | GREAT DISCOMFORT | Yes |

## 5. Extension: C4 Hourly summary

**What it does.** 
Every hour a timer Function calculates the average, minimum and maximum of temperature, humidity and humidex for the past hour and stores one summary document. The dashboard shows the latest summaries in a table.

**How it works.**
- `hourlySummary` (timer trigger, schedule `0 0 * * * *`): a Cosmos DB input binding reads the 300 newest readings of device `s16-2026512819`. The code keeps the readings of the last hour, calculates average, minimum and maximum, and a Cosmos DB output binding writes one document with `type: "summary"` into the same container (partition key `/deviceId`). No new container was created.
- The summary fields are named `tempAvg`, `humidexAvg` and so on. There is no field called `humidex` in a summary, so `getReadings` and the dashboard never mix summaries with readings.
- `getSummaries` (HTTP trigger, route `/api/summaries`) returns the 5 newest summaries.
- The dashboard loads `/api/summaries` and refreshes the table every minute.
- To test it without waiting an hour, I temporarily changed the schedule to every 2 minutes and then changed it back.

**Why I chose it.** C4 is not marked self-study in the brief, so it is within what was taught, and it only needs a timer trigger and Cosmos DB bindings. It needs no new Azure service and no new Cosmos DB container, which keeps it inside the Azure for Students limits.

## 6. Problems and solutions

1. **Outlook connector returned HTTP 429 (too many requests).** While the simulated sensor stayed above both thresholds, every reading (one every 20 seconds) tried to send an email and the connector throttled the Logic App. I stopped the simulator, waited, and tested with one reading at a time, moving the sliders back below the thresholds right after each test.
2. **Azure Monitor lookback period.** The card asks for an alert after 10 minutes of silence, but a metric alert only offers windows of 1, 5, 15 or 30 minutes. I used a 5 minute window evaluated every minute.
3. **Every reading reached the dashboard twice.** Both `processTelemetry` and `broadcastReading` send the reading to SignalR. The dashboard ignores a reading whose `deviceId` and `receivedAt` were already shown, so each reading is displayed and counted once.
4. **Function key in the dashboard URL.** The first version of `getReadings` needed a function key (`?code=`), which would have ended up in the repository. I changed it to anonymous access, so no key is needed in the dashboard.

## 7. Demo video
https://drive.google.com/file/d/13FfeVoZBmxuLKL_-y2c4b13Krz-p391B/view?usp=sharing
