# bms-wokwi-internship
Integrated Battery Management System (BMS) — Wokwi Internship Project

Integrated embedded systems internship project implementing **Tasks 1–6** inside one Wokwi project: cell sensing and pack estimation, protection logic, LCD status display, fault state machine (FSM), event-driven telemetry with an offline FIFO queue and non-blocking Wi-Fi/Blynk reconnect, plus composite risk analytics, fault history, and operator recommendations.

 Links & Deliverables
- **Wokwi Project:** https://wokwi.com/projects/481322295943149569
- **Project Report:**https://drive.google.com/file/d/1OpinnFZinj_QJUoDP3wFZGg3Q9KjfBY5/view?usp=drive_link
- **Task 1 Demo Video:** https://drive.google.com/file/d/1bLdgPNhY9_44Z9YeB5dAEQdDC7B_TH9S/view?usp=drive_link
- **Task 2 Demo Video:** https://drive.google.com/file/d/1bqwptTe_-Ihn_usoaqZkrWtdM6uW9gLv/view?usp=drive_link
- **Task 3 Demo Video:**https://drive.google.com/file/d/1MR4x1IOK4rfnU66_ZsMOkR5UquQRYRGk/view?usp=drive_link
- **Task 4 Demo Video:** https://drive.google.com/file/d/1eZT_FdvCMHXyqnYyCn0nojjplYdHEceG/view?usp=drive_link
- **Task 5 Demo Video:** https://drive.google.com/file/d/1pZzh_cJh9oUu_Wy7RCFYlQJLRijuHYNF/view?usp=drive_link
- **Task 6 Demo Video:** https://drive.google.com/file/d/1RF6OhqpvHvNi9GpWhwxmd-n8KpghKsAa/view?usp=drive_link
  
 Architecture & Workflow Diagrams
System Architecture:https://drive.google.com/file/d/1or1kIxNfZFadmn-VvlUUPzZwcNCwknQM/view?usp=drive_link
Workflow Diagram:https://drive.google.com/file/d/1JdqOletL1WszeCv2ocGmWPpzH3922zhs/view?usp=drive_link

 Task Summary (Tasks 1–6)
- Task 1 — Sensing & Pack Estimation: Cell voltage acquisition, SoC tracking, and weakest/strongest cell detection (`bms_engine.h`, `bms_engine.cpp`, `bms_config.h`).
- Task 2 — Protection Logic: Threshold checks and relay trip/recovery rules (`TASK2_protection.h`, `TASK2_protection.cpp`).
- Task 3 — Local Display:LCD status rendering and live indicator updates (`lcd_engine.h`, `lcd_engine.cpp`).
- Task 4 — Fault State Machine (FSM): Non-blocking state transitions across nominal, balancing, warning, fault, and lockout (`fault_fsm.h`, `fault_fsm.cpp`).
- Task 5 — Event-Driven Telemetry & Offline Queue: Delta filtering, 32-slot FIFO ring buffer, non-blocking Wi-Fi/Blynk reconnect with RSSI health, and ordered `QUEUED` -> `LIVE` replay (`task5_telemetry_queue.*`, `link_manager.*`, `telemetry.*`, `cloud_glue.h`).
- Task 6 — Analytics & Decision Dashboard: Composite risk score (0–100), cell imbalance in mV, 20-entry fault history, severity colors, and maintenance advice (`task6_analytics_engine.*`, `cloud_glue.h`).

Repository Structure
- `firmware` —  (`sketch.ino`,`diagram.json`, `libraries.txt`, `secrets.example.h`, `bms_config.h`, `bms_engine.*`, `TASK2_protection.*`, `lcd_engine.*`, `fault_fsm.*`, `link_manager.*`, `telemetry.*`, `task5_telemetry_queue.*`, `task6_analytics_engine.*`, `cloud_glue.h`)
- `docs/` — Project report and architecture/workflow diagrams
- `screenshots/` — Output screenshots for Tasks 1–6

 Serial Monitor Demo Commands
- `o` — Simulate Wi-Fi/Blynk outage
- `r` — Restore connectivity and drain queued telemetry (FIFO)
- `f` — Toggle manual fault / lockout injection

Task 5 & Task 6 Blynk Virtual Pin Map
- `V0`–`V5`: Cell voltages (1–6)
- `V6` / `V7`: Weakest / strongest cell index
- `V8`: Relay status (`0` = open, `1` = closed)
- `V9`: Fault FSM state
- `V10`: Wi-Fi RSSI (dBm)
- `V11`: Offline queue depth
- `V12`: Telemetry origin (`LIVE` vs `QUEUED`)
- `V13`: Composite risk score (colored by state severity)
- `V14`: Cell imbalance (mV)
- `V15`: Pack SoC (%)
- `V17`: Executive summary (`Health | Uptime | Faults | State`)
- `V18`: Maintenance recommendation
- `V19` / `V20`: Latest fault reason and state

Output Screenshots (Tasks 1–6)
| Task | Description | Preview |
| :--- | :--- | :--- |
| Task 1 | Cell sensing & pack estimation | https://drive.google.com/file/d/1SQ5-VZVI2sjGwI7dRn8qtxceSBVAeJo2/view?usp=drive_link
| Task 2 | Protection & relay trip logic |https://drive.google.com/file/d/1PKdJpU9j8UVTgwnaEXa1BUSQUtwBXn7U/view?usp=drive_link
| Task 3 | LCD status display | https://drive.google.com/file/d/14ipv-uXlxdx6vyS6VvZReoHLJYdMURMF/view?usp=drive_link
| Task 4 | Fault FSM transitions | https://drive.google.com/file/d/1-Hrsg_hyHcTdAAMhP4R1jLgFcd3p3X0Z/view?usp=drive_link
| Task 5 | Outage queue & FIFO replay | https://drive.google.com/file/d/1iNPFVIgE9mD_6_PJamL-JcwwGUPmGLUP/view?usp=drive_link
| Task 6 | Risk score, lockout & advice | https://drive.google.com/file/d/1GBtvuHijHQhlCYOpqjkkzGkOzhX2-mHk/view?usp=drive_link

