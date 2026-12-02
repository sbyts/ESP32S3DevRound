# User Manual: Smart Lighting Link (Climate Station + Ridy-10-Lite)

This guide explains how the **Climate Station** hub and the **Ridy-10-Lite** desk lamp work together, how to control your lighting manually or via schedules, and how to configure custom automation scenarios without cloud services.

---

## 1. How the System Works (3 Core Rules)

To get the most out of the system, keep three simple principles in mind:

1. **The Station is the brain; the Lamp is the actuator.** The station continuously monitors the time of day, ambient light level (BH1750), and human presence (LD2410 radar), then sends ready-to-execute commands to the lamp.
2. **Top rule wins.** Scenarios are evaluated from top to bottom (`#1` ➔ `#8`). The first enabled rule whose conditions match (time window, days of the week, darkness threshold, presence) takes control of the lamp.
3. **Human input always takes priority.** If you touch the lamp's physical sensor or change its state in the lamp's Web UI, the lamp enters manual override mode (**`OVR LOCKED`**) and stops obeying schedules until you unlock it or leave the room.

---

## 2. Hands-Free & Physical Control

### On the Desk Lamp (Ridy-10-Lite)
* **Short touch on sensor:** Turn the light ON or OFF.
* **Double touch / mode tap (depending on settings):** Cycle color temperature (`3000K Warm` ➔ `6000K Cool` ➔ `4500K Mix`).
* **Touch and hold:** Smoothly dim or brighten (`10%–100%`).
* *Note:* When **`Manual Override Lock`** is enabled on the lamp, any physical touch temporarily locks automation (`OVR LOCKED`) in your favor.

### On the Climate Station
* **Radar / Lamp Link Screen:** Displays live room presence, a countdown arc before auto-off when you leave, and the lamp's connection status (`ONLINE` / `UNREACHABLE`).
* **Auto-Off Delay:** Once you leave your desk, the station waits for the configured delay (10–30 sec by default) and smoothly turns the lamp off.

---

## 3. Browser Control (Web UI)

Open the station's address in any phone or desktop browser:
* **`http://climate-station.local`** (or the IP address shown on the station screen)
* **Username:** `admin` | **Password:** your admin password (default: `admin`)

### `SCENARIOS` Tab — Lighting & Schedule Control

The top status bar shows the live state of the automation engine:
* **`ACTIVE: #...`** — Displays which scenario is currently running (or `IDLE` if no lighting is needed right now).
* **`Lamp #1: ON / OFF`** — Live power state of the desk lamp.
* **`Lamp #1: OVR LOCKED` + `[ Unlock OVR ]` button** — Appears whenever you adjust the lamp manually. Click **`Unlock OVR`** to immediately return the lamp to automated scenario control.
* **`AUTO` Toggle (top right):** Master automation switch. Turning it `OFF` pauses all scenario commands without deleting your rules.

#### Controls on Each Scenario Card:
* **`▲` / `▼`** — Change rule priority (move a scenario higher or lower in the evaluation list).
* **`ON` / `OFF`** — Quickly enable or disable an individual rule.
* **`Test 5s`** — **Instant preview**: turns the lamp on for 5 seconds using that rule's color temperature and brightness so you can test the look without waiting for the scheduled time.
* **`Edit`** — Expands detailed rule settings (name, light mode, time window, lux trigger, hysteresis, brightness, days, sensors).
* **`Save Scenarios to NVS`** (bottom button) — **Always click after making changes** to persist your rules into the station's non-volatile flash memory.

---

## 4. Ready-to-Use Scenario Recipes

### Recipe 1: Daily Fixed Schedule (Day, Evening & Night)
Best for predictable work and relaxation routines. Brightness stays rock-solid even if light from the lamp hits the station's light sensor.
1. **#1 Day Focus (`08:00 – 18:00`):** Mode `COOL 6000K` (crisp daylight), Brightness **`85%`**, `Max Lux = 120`, `Station Hub` radar enabled.
2. **#2 Evening Relax (`18:00 – 23:30`):** Mode `WARM 3000K` (cozy warm), Brightness **`55%`**, `Max Lux = 80`, `Station Hub` radar enabled.
3. **#3 Night Dim (`23:30 – 08:00`):** Mode `WARM 3000K` (nightlight), Brightness **`15%`**, `Lux Sensors` left empty (triggers regardless of ambient light), `Station Hub` radar enabled.

### Recipe 2: Adaptive Auto-Brightness for Cloudy Days (`0% / AUTO`)
If you want the lamp to automatically scale its brightness based on natural daylight outside:
1. Open an unused slot (e.g., **#4**) and click **`Edit`**.
2. Set Light Mode to `MIX 4500K` and drag the **Brightness** slider all the way left to **`0%`** (Adaptive Auto mode).
3. Set **`Max Lux = 150`**, select `Station Hub` under `Lux Sensors`, and move the card to position **#1** using **`▲`**.
4. *How it behaves:* At dusk (`~150 lx`), the lamp starts gently at `20%–30%`. As the room gets darker, it smoothly ramps brightness up to `100%`.

---

## 5. Quick Troubleshooting

| Issue | Cause | Solution |
| :--- | :--- | :--- |
| **Lamp ignores scenarios and `Test 5s`** | Manual override lock is active after touching the lamp, or sync is disabled. | Check the station's `SCENARIOS` tab: if **`Lamp #1: OVR LOCKED`** is shown, click **`Unlock OVR`**. Also verify **`Station Sync = ON`** in the lamp's Web UI. |
| **Light does not turn on during the day while I'm at my desk** | The room is brighter than the active rule's `Max Lux` threshold. | Click **`Edit`** on the daytime rule and increase **`Max Lux`** (e.g., from `120` to `250`), or deselect `Station Hub` in `Lux Sensors` to trigger regardless of ambient light. |
| **Scenario changes disappear after reboot** | Changes were only held in temporary browser/RAM state. | Always click the orange **`Save Scenarios to NVS`** button at the bottom of the page after editing or reordering rules. |
| **Station screen periodically shows `UNREACHABLE`** | Temporary Wi-Fi drop or the lamp is rebooting. | Verify in `CONFIG & WI-FI` that the Lamp URL (`http://ridy-lamp.local` or static IP) and `Lamp Link API Key` match the lamp's settings. |