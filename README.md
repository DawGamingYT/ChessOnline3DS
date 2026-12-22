# ♟️ ChessOnline3DS

🎮 **Platform:** Nintendo 3DS / 2DS | 💻 **Language:** C / citro2d | 📦 **Format:** `.cia`

**ChessOnline3DS** is a Chess game for the Nintendo 3DS featuring a built-in **Solo AI mode** by default and **live online matchmaking (`15+10` Classical)** via the **Free Internet Chess Server (`freechess.org`)**, complete with an integrated opponent chat and AZERTY touch keyboard!

---

## ✨ Features

* **Solo vs AI (Default):** Play offline immediately against a built-in chess AI with piece capture evaluation.
* **Live Online Chess (`freechess.org:5000`):** Tap **ONLINE 15+10** to connect as an isolated guest session, automatically seek a `15+10` opponent worldwide, and sync the board (`Style 12`) in real time.
* **Opponent Chat + AZERTY Touch Keyboard:** Send quick chat presets (`GG!`, `Bien joué !`, `Merci !`, `Revanche ?`) or custom messages via the built-in AZERTY keyboard (`say` command on FICS).
* **Custom Pixel Art Chess Icon** on the 3DS HOME Menu.
* Runs smoothly at **60 FPS** on both Old 3DS/2DS and New 3DS/2DS.

---

## 🎮 Controls

| Input | Action |
| :--- | :--- |
| **Touch Board (8×8)** | Tap your piece, then tap the target square to move |
| **SOLO AI** (Touch) | Switch to offline play against the AI |
| **ONLINE 15+10** (Touch) | Connect to FICS (`freechess.org`) and seek a `15+10` match |
| **CHAT** (Touch) | Open quick chat presets or the built-in AZERTY keyboard |
| **NEW SEEK / RESET** (Touch) | Start a new online match search or reset the solo board |
| **Start** | Exit to HOME Menu |

---

## 📥 Installation (Nintendo 3DS with Luma3DS)

### Option A: Wireless Install via QR Code (FBI)
1. Ensure your 3DS is connected to Wi-Fi and open **FBI**.
2. Go to **Remote Install** > **Scan QR Code**.
3. Scan the QR code below (or from the **[Releases](../../releases/latest)** page) and confirm installation:

![FBI QR Code](../../releases/download/latest/qr.png)

### Option B: Manual Install via SD Card
1. Go to the **[Releases](../../releases/latest)** page and download **`ChessOnline3DS.cia`**.
2. Copy **`ChessOnline3DS.cia`** to your 3DS SD card (e.g. inside the `cias/` folder).
3. Open **FBI** on your 3DS, navigate to `SD` > `cias/`, select **`ChessOnline3DS.cia`**, and choose **Install and delete CIA**.

---

## 🛠️ Automated Cloud Build
Every commit automatically compiles the `.cia` file, custom Chess icon, and QR code using **GitHub Actions**, **devkitARM**, **citro2d**, **bannertool**, and **makerom**.
