#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <malloc.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>

#define SOC_ALIGN      0x1000
#define SOC_BUFFERSIZE 0x100000

static u32 *SOC_buffer = NULL;
int sock = -1;
bool ficsLogged = false;

char board[8][8];
int mode = 1;          // 1=Solo IA (par défaut), 2=Online FICS 15+10
int subView = 0;       // 0=Échiquier, 1=Menu Chat, 2=Clavier AZERTY
int myColor = 1;       // 1=Blancs, -1=Noirs
int turn = 1;          // 1=Blancs, -1=Noirs
int selR = -1, selC = -1;
int botTimer = 0;

char statusMsg[64] = "Solo vs AI - Your Turn (White)";
char lastMove[32]  = "None";
char chatLog[80]   = "Chat: Ready";
char rxBuf[2048];
int  rxLen = 0;

void resetChessBoard(void) {
    const char* init[8] = {
        "rnbqkbnr",
        "pppppppp",
        "........",
        "........",
        "........",
        "........",
        "PPPPPPPP",
        "RNBQKBNR"
    };
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++)
            board[r][c] = init[r][c];
    turn = 1;
    selR = -1;
    selC = -1;
    botTimer = 0;
    subView = 0;
}

int pieceSide(char p) {
    if (p >= 'A' && p <= 'Z') return 1;
    if (p >= 'a' && p <= 'z') return -1;
    return 0;
}

bool isPathClear(int r1, int c1, int r2, int c2) {
    int dr = (r2 > r1) ? 1 : (r2 < r1) ? -1 : 0;
    int dc = (c2 > c1) ? 1 : (c2 < c1) ? -1 : 0;
    int r = r1 + dr, c = c1 + dc;
    while (r != r2 || c != c2) {
        if (board[r][c] != '.') return false;
        r += dr; c += dc;
    }
    return true;
}

bool isValidMove(int r1, int c1, int r2, int c2, int side) {
    if (r1 < 0 || r1 > 7 || c1 < 0 || c1 > 7 || r2 < 0 || r2 > 7 || c2 < 0 || c2 > 7) return false;
    if (r1 == r2 && c1 == c2) return false;
    char p = board[r1][c1];
    if (pieceSide(p) != side) return false;
    if (pieceSide(board[r2][c2]) == side) return false;

    int dr = r2 - r1, dc = c2 - c1;
    int adr = abs(dr), adc = abs(dc);
    char up = toupper((unsigned char)p);

    if (up == 'P') {
        int dir = (side == 1) ? -1 : 1;
        int startRow = (side == 1) ? 6 : 1;
        if (dc == 0 && dr == dir && board[r2][c2] == '.') return true;
        if (dc == 0 && r1 == startRow && dr == 2 * dir && board[r1 + dir][c1] == '.' && board[r2][c2] == '.') return true;
        if (adc == 1 && dr == dir && pieceSide(board[r2][c2]) == -side) return true;
        return false;
    }
    if (up == 'N') return (adr == 2 && adc == 1) || (adr == 1 && adc == 2);
    if (up == 'B') return (adr == adc) && isPathClear(r1, c1, r2, c2);
    if (up == 'R') return (dr == 0 || dc == 0) && isPathClear(r1, c1, r2, c2);
    if (up == 'Q') return ((adr == adc) || (dr == 0 || dc == 0)) && isPathClear(r1, c1, r2, c2);
    if (up == 'K') return (adr <= 1 && adc <= 1);
    return false;
}

void execMove(int r1, int c1, int r2, int c2) {
    char p = board[r1][c1];
    if (toupper((unsigned char)p) == 'P' && (r2 == 0 || r2 == 7)) {
        p = (pieceSide(p) == 1) ? 'Q' : 'q';
    }
    board[r2][c2] = p;
    board[r1][c1] = '.';
    snprintf(lastMove, sizeof(lastMove), "%c%d-%c%d", 'a' + c1, 8 - r1, 'a' + c2, 8 - r2);
    turn = -turn;
}
void makeAIMove(void) {
    int bestScore = -9999, br1 = -1, bc1 = -1, br2 = -1, bc2 = -1;
    for (int r1 = 0; r1 < 8; r1++) {
        for (int c1 = 0; c1 < 8; c1++) {
            if (pieceSide(board[r1][c1]) != -1) continue;
            for (int r2 = 0; r2 < 8; r2++) {
                for (int c2 = 0; c2 < 8; c2++) {
                    if (!isValidMove(r1, c1, r2, c2, -1)) continue;
                    char cap = toupper((unsigned char)board[r2][c2]);
                    int sc = (rand() % 10);
                    if (cap == 'P') sc += 20;
                    else if (cap == 'N' || cap == 'B') sc += 60;
                    else if (cap == 'R') sc += 100;
                    else if (cap == 'Q') sc += 180;
                    else if (cap == 'K') sc += 900;
                    if (sc > bestScore) { bestScore = sc; br1 = r1; bc1 = c1; br2 = r2; bc2 = c2; }
                }
            }
        }
    }
    if (br1 >= 0) {
        execMove(br1, bc1, br2, bc2);
        snprintf(statusMsg, sizeof(statusMsg), "Solo vs AI - Your Turn (White)");
    }
}

void sendFICS(const char* cmd) {
    if (sock < 0) return;
    char out[128];
    snprintf(out, sizeof(out), "%s\r\n", cmd);
    send(sock, out, strlen(out), 0);
}

void sendChessChat(const char* txt) {
    snprintf(chatLog, sizeof(chatLog), "You: %.65s", txt);
    if (mode == 2 && ficsLogged) {
        char cmd[128];
        snprintf(cmd, sizeof(cmd), "say %s", txt);
        sendFICS(cmd);
    }
}

void disconnectFICS(void) {
    if (sock >= 0) {
        sendFICS("quit");
        close(sock);
        sock = -1;
    }
    ficsLogged = false;
    rxLen = 0;
}

void connectFICS(void) {
    disconnectFICS();
    mode = 2;
    myColor = 1;
    resetChessBoard();
    snprintf(statusMsg, sizeof(statusMsg), "Connecting freechess.org...");

    struct hostent* he = gethostbyname("freechess.org");
    if (!he) { snprintf(statusMsg, sizeof(statusMsg), "Wi-Fi / DNS Error"); return; }

    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) { snprintf(statusMsg, sizeof(statusMsg), "Socket Error"); return; }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(5000);
    memcpy(&addr.sin_addr, he->h_addr_list[0], he->h_length);

    if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        snprintf(statusMsg, sizeof(statusMsg), "FICS Server Unreachable");
        close(sock); sock = -1; return;
    }

    int flags = fcntl(sock, F_GETFL, 0);
    fcntl(sock, F_SETFL, flags | O_NONBLOCK);
    snprintf(statusMsg, sizeof(statusMsg), "Logging in as Guest...");
}

void parseFICSLine(char* line) {
    if (strstr(line, "login:")) {
        sendFICS("guest");
    } else if (strstr(line, "Press return to enter the server")) {
        sendFICS("");
        sendFICS("set style 12");
        sendFICS("set seek 0");
        sendFICS("seek 15 10");
        ficsLogged = true;
        snprintf(statusMsg, sizeof(statusMsg), "Searching 15+10 opponent...");
    } else if (strstr(line, " tells you: ")) {
        char* msg = strstr(line, " tells you: ") + 12;
        snprintf(chatLog, sizeof(chatLog), "Opp: %.65s", msg);
    } else if (strncmp(line, "<12> ", 5) == 0) {
        char rows[8][16];
        char turnCh = 'W';
        int relation = 0;
        int parsed = sscanf(line + 5, "%15s %15s %15s %15s %15s %15s %15s %15s %c %*d %*d %*d %*d %*d %*d %*d %*s %*s %d",
                            rows[0], rows[1], rows[2], rows[3], rows[4], rows[5], rows[6], rows[7], &turnCh, &relation);
        if (parsed == 10) {
            for (int r = 0; r < 8; r++) {
                for (int c = 0; c < 8; c++) {
                    board[r][c] = (rows[r][c] == '-') ? '.' : rows[r][c];
                }
            }
            turn = (turnCh == 'W') ? 1 : -1;
            if (relation == 1) {
                myColor = turn;
                snprintf(statusMsg, sizeof(statusMsg), "Online 15+10 - Your Turn!");
            } else if (relation == -1) {
                myColor = -turn;
                snprintf(statusMsg, sizeof(statusMsg), "Online 15+10 - Opponent Turn");
            }
        }
    }
}

void pollFICS(void) {
    if (mode != 2 || sock < 0) return;
    char tmp[512];
    int n = recv(sock, tmp, sizeof(tmp) - 1, 0);
    if (n > 0) {
        for (int i = 0; i < n; i++) {
            if (tmp[i] == '\r') continue;
            if (tmp[i] == '\n') {
                rxBuf[rxLen] = '\0';
                if (rxLen > 0) parseFICSLine(rxBuf);
                rxLen = 0;
            } else if (rxLen < (int)sizeof(rxBuf) - 1) {
                rxBuf[rxLen++] = tmp[i];
                if (rxLen >= 6 && strncmp(rxBuf + rxLen - 6, "login:", 6) == 0) {
                    rxBuf[rxLen] = '\0';
                    parseFICSLine(rxBuf);
                    rxLen = 0;
                }
            }
        }
    }
}
int main(int argc, char* argv[]) {
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();

    SOC_buffer = (u32*)memalign(SOC_ALIGN, SOC_BUFFERSIZE);
    if (SOC_buffer) socInit(SOC_buffer, SOC_BUFFERSIZE);

    srand(osGetTime());
    resetChessBoard();

    C3D_RenderTarget* top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget* bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    C2D_TextBuf dynBuf = C2D_TextBufNew(4096);

    u32 cBg     = C2D_Color32(22, 24, 34, 255);
    u32 cCard   = C2D_Color32(34, 38, 52, 255);
    u32 cKey    = C2D_Color32(52, 58, 78, 255);
    u32 cLight  = C2D_Color32(235, 225, 200, 255);
    u32 cDark   = C2D_Color32(115, 145, 95, 255);
    u32 cSel    = C2D_Color32(245, 205, 55, 255);
    u32 cWhiteP = C2D_Color32(255, 255, 255, 255);
    u32 cBlackP = C2D_Color32(25, 28, 38, 255);
    u32 cBlue   = C2D_Color32(45, 115, 215, 255);
    u32 cCyan   = C2D_Color32(45, 195, 240, 255);
    u32 cGreen  = C2D_Color32(34, 165, 95, 255);
    u32 cOrange = C2D_Color32(215, 120, 40, 255);
    u32 cRed    = C2D_Color32(195, 55, 65, 255);

    const char* rowsLow[4] = {"1234567890", "azertyuiop", "qsdfghjklm", "wxcvbn,.!?"};
    const char* rowsUp[4]  = {"1234567890", "AZERTYUIOP", "QSDFGHJKLM", "WXCVBN'-:?"};
    bool maj = true;
    char kbBuf[64] = "";

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();
        touchPosition tc;
        hidTouchRead(&tc);

        if (kDown & KEY_START) break;
        pollFICS();

        if (mode == 1 && turn == -1) {
            if (++botTimer >= 25) { botTimer = 0; makeAIMove(); }
        }

        if (kDown & KEY_TOUCH) {
            if (subView == 0) {
                if (tc.px >= 12 && tc.px < 212 && tc.py >= 20 && tc.py < 220 && turn == myColor) {
                    int c = (tc.px - 12) / 25, r = (tc.py - 20) / 25;
                    if (selR == -1) {
                        if (pieceSide(board[r][c]) == myColor) { selR = r; selC = c; }
                    } else {
                        if (isValidMove(selR, selC, r, c, myColor)) {
                            char mv[16];
                            snprintf(mv, sizeof(mv), "%c%d%c%d", 'a' + selC, 8 - selR, 'a' + c, 8 - r);
                            execMove(selR, selC, r, c);
                            if (mode == 2 && ficsLogged) { sendFICS(mv); snprintf(statusMsg, sizeof(statusMsg), "Online 15+10 - Opponent Turn"); }
                            else snprintf(statusMsg, sizeof(statusMsg), "AI Thinking...");
                        }
                        selR = -1; selC = -1;
                    }
                }
                else if (tc.px >= 222 && tc.px <= 312 && tc.py >= 18 && tc.py <= 62) {
                    disconnectFICS(); mode = 1; myColor = 1; resetChessBoard();
                    snprintf(statusMsg, sizeof(statusMsg), "Solo vs AI - Your Turn (White)");
                }
                else if (tc.px >= 222 && tc.px <= 312 && tc.py >= 70 && tc.py <= 114) {
                    connectFICS();
                }
                else if (tc.px >= 222 && tc.px <= 312 && tc.py >= 122 && tc.py <= 166) {
                    subView = 1;
                }
                else if (tc.px >= 222 && tc.px <= 312 && tc.py >= 174 && tc.py <= 218) {
                    if (mode == 2 && ficsLogged) { sendFICS("resign"); sendFICS("seek 15 10"); }
                    else { resetChessBoard(); snprintf(statusMsg, sizeof(statusMsg), "Solo vs AI - Your Turn (White)"); }
                }
            } else if (subView == 1) {
                if (tc.py >= 38 && tc.py <= 74) {
                    if (tc.px >= 15 && tc.px <= 155)      { sendChessChat("GG!"); subView = 0; }
                    else if (tc.px >= 165 && tc.px <= 305) { sendChessChat("Bien joue !"); subView = 0; }
                } else if (tc.py >= 82 && tc.py <= 118) {
                    if (tc.px >= 15 && tc.px <= 155)      { sendChessChat("Merci !"); subView = 0; }
                    else if (tc.px >= 165 && tc.px <= 305) { sendChessChat("Revanche ?"); subView = 0; }
                }
                else if (tc.px >= 15 && tc.px <= 305 && tc.py >= 130 && tc.py <= 172) { kbBuf[0] = '\0'; maj = true; subView = 2; }
                else if (tc.px >= 80 && tc.px <= 240 && tc.py >= 186 && tc.py <= 224) subView = 0;
            } else if (subView == 2) {
                int len = strlen(kbBuf);
                if (tc.py >= 45 && tc.py <= 190 && tc.px >= 5 && tc.px <= 315) {
                    int r = (tc.py - 45) / 37, c = (tc.px - 5) / 31;
                    if (r >= 0 && r < 4 && c >= 0 && c < 10 && len < 55) {
                        const char* src = maj ? rowsUp[r] : rowsLow[r];
                        kbBuf[len] = src[c]; kbBuf[len + 1] = '\0'; maj = false;
                    }
                } else if (tc.py >= 195 && tc.py <= 233) {
                    if (tc.px >= 5 && tc.px <= 55) maj = !maj;
                    else if (tc.px >= 60 && tc.px <= 155 && len < 55) { kbBuf[len] = ' '; kbBuf[len + 1] = '\0'; }
                    else if (tc.px >= 160 && tc.px <= 210 && len > 0) kbBuf[len - 1] = '\0';
                    else if (tc.px >= 215 && tc.px <= 262) subView = 0;
                    else if (tc.px >= 267 && tc.px <= 315) { if (len > 0) sendChessChat(kbBuf); subView = 0; }
                }
            }
        }
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TextBufClear(dynBuf);

        C2D_TargetClear(top, cBg);
        C2D_SceneBegin(top);
        C2D_DrawRectSolid(0, 0, 0, 400, 22, cCard);
        C2D_DrawRectSolid(0, 218, 0, 400, 22, cCard);

        C2D_Text tStat, tChat;
        C2D_TextParse(&tStat, dynBuf, statusMsg);
        C2D_TextParse(&tChat, dynBuf, chatLog);
        C2D_TextOptimize(&tStat); C2D_TextOptimize(&tChat);
        C2D_DrawText(&tStat, C2D_WithColor | C2D_AlignCenter, 200.0f, 4.0f, 0.5f, 0.45f, 0.45f, cWhiteP);
        C2D_DrawText(&tChat, C2D_WithColor, 10.0f, 222.0f, 0.5f, 0.44f, 0.44f, cSel);

        float sz = 23.0f, bx = 45.0f, by = 28.0f;
        for (int r = 0; r < 8; r++) {
            for (int c = 0; c < 8; c++) {
                u32 sq = ((r + c) % 2 == 0) ? cLight : cDark;
                if (r == selR && c == selC) sq = cSel;
                C2D_DrawRectSolid(bx + c * sz, by + r * sz, 0, sz, sz, sq);
                char p = board[r][c];
                if (p != '.') {
                    char str[2] = {toupper((unsigned char)p), '\0'};
                    u32 pCol = (pieceSide(p) == 1) ? cWhiteP : cBlackP;
                    if (pieceSide(p) == 1) C2D_DrawCircleSolid(bx + c * sz + 11.5f, by + r * sz + 11.5f, 0, 8.8f, cBlackP);
                    C2D_Text tP; C2D_TextParse(&tP, dynBuf, str); C2D_TextOptimize(&tP);
                    C2D_DrawText(&tP, C2D_WithColor | C2D_AlignCenter, bx + c * sz + 11.5f, by + r * sz + 3.0f, 0.5f, 0.52f, 0.52f, pCol);
                }
            }
        }

        char sideInfo[64];
        snprintf(sideInfo, sizeof(sideInfo), "Mode: %s\nCadence: 15+10\nLast: %s\nSTART: Exit",
                 (mode == 1) ? "Solo AI" : "Online FICS", lastMove);
        C2D_Text tSide; C2D_TextParse(&tSide, dynBuf, sideInfo); C2D_TextOptimize(&tSide);
        C2D_DrawText(&tSide, C2D_WithColor, 245.0f, 45.0f, 0.5f, 0.45f, 0.45f, cWhiteP);

        C2D_TargetClear(bot, cBg);
        C2D_SceneBegin(bot);

        if (subView == 0) {
            for (int r = 0; r < 8; r++) {
                for (int c = 0; c < 8; c++) {
                    u32 sq = ((r + c) % 2 == 0) ? cLight : cDark;
                    if (r == selR && c == selC) sq = cSel;
                    C2D_DrawRectSolid(12.0f + c * 25.0f, 20.0f + r * 25.0f, 0, 25, 25, sq);
                    char p = board[r][c];
                    if (p != '.') {
                        char str[2] = {toupper((unsigned char)p), '\0'};
                        u32 pCol = (pieceSide(p) == 1) ? cWhiteP : cBlackP;
                        if (pieceSide(p) == 1) C2D_DrawCircleSolid(12.0f + c * 25.0f + 12.5f, 20.0f + r * 25.0f + 12.5f, 0, 9.5f, cBlackP);
                        C2D_Text tP; C2D_TextParse(&tP, dynBuf, str); C2D_TextOptimize(&tP);
                        C2D_DrawText(&tP, C2D_WithColor | C2D_AlignCenter, 12.0f + c * 25.0f + 12.5f, 20.0f + r * 25.0f + 4.0f, 0.5f, 0.55f, 0.55f, pCol);
                    }
                }
            }

            C2D_Text tB1, tB2, tB3, tB4;
            C2D_TextParse(&tB1, dynBuf, "SOLO AI");
            C2D_TextParse(&tB2, dynBuf, "ONLINE 15+10");
            C2D_TextParse(&tB3, dynBuf, "CHAT");
            C2D_TextParse(&tB4, dynBuf, (mode == 2) ? "NEW SEEK" : "RESET");
            C2D_TextOptimize(&tB1); C2D_TextOptimize(&tB2); C2D_TextOptimize(&tB3); C2D_TextOptimize(&tB4);

            C2D_DrawRectSolid(222, 18, 0, 90, 44, (mode == 1) ? cGreen : cCard);
            C2D_DrawText(&tB1, C2D_WithColor | C2D_AlignCenter, 267.0f, 32.0f, 0.5f, 0.45f, 0.45f, cWhiteP);

            C2D_DrawRectSolid(222, 70, 0, 90, 44, (mode == 2) ? cBlue : cCard);
            C2D_DrawText(&tB2, C2D_WithColor | C2D_AlignCenter, 267.0f, 84.0f, 0.5f, 0.40f, 0.40f, cWhiteP);

            C2D_DrawRectSolid(222, 122, 0, 90, 44, cCyan);
            C2D_DrawText(&tB3, C2D_WithColor | C2D_AlignCenter, 267.0f, 136.0f, 0.5f, 0.48f, 0.48f, cBlackP);

            C2D_DrawRectSolid(222, 174, 0, 90, 44, cRed);
            C2D_DrawText(&tB4, C2D_WithColor | C2D_AlignCenter, 267.0f, 188.0f, 0.5f, 0.43f, 0.43f, cWhiteP);
        } else if (subView == 1) {
            C2D_Text tChH, tQ1, tQ2, tQ3, tQ4, tKb, tBk;
            C2D_TextParse(&tChH, dynBuf, "FICS Opponent Chat");
            C2D_TextParse(&tQ1, dynBuf, "GG!");       C2D_TextParse(&tQ2, dynBuf, "Bien joue !");
            C2D_TextParse(&tQ3, dynBuf, "Merci !");   C2D_TextParse(&tQ4, dynBuf, "Revanche ?");
            C2D_TextParse(&tKb, dynBuf, "CLAVIER AZERTY");
            C2D_TextParse(&tBk, dynBuf, "RETOUR");
            C2D_TextOptimize(&tChH); C2D_TextOptimize(&tQ1); C2D_TextOptimize(&tQ2);
            C2D_TextOptimize(&tQ3); C2D_TextOptimize(&tQ4); C2D_TextOptimize(&tKb); C2D_TextOptimize(&tBk);

            C2D_DrawText(&tChH, C2D_WithColor | C2D_AlignCenter, 160.0f, 12.0f, 0.5f, 0.50f, 0.50f, cCyan);
            C2D_DrawRectSolid(15, 38, 0, 140, 36, cCard);   C2D_DrawText(&tQ1, C2D_WithColor | C2D_AlignCenter, 85, 48, 0.5f, 0.50f, 0.50f, cSel);
            C2D_DrawRectSolid(165, 38, 0, 140, 36, cCard);  C2D_DrawText(&tQ2, C2D_WithColor | C2D_AlignCenter, 235, 48, 0.5f, 0.46f, 0.46f, cWhiteP);
            C2D_DrawRectSolid(15, 82, 0, 140, 36, cCard);   C2D_DrawText(&tQ3, C2D_WithColor | C2D_AlignCenter, 85, 92, 0.5f, 0.46f, 0.46f, cCyan);
            C2D_DrawRectSolid(165, 82, 0, 140, 36, cCard);  C2D_DrawText(&tQ4, C2D_WithColor | C2D_AlignCenter, 235, 92, 0.5f, 0.46f, 0.46f, cGreen);
            C2D_DrawRectSolid(15, 130, 0, 290, 42, cBlue);  C2D_DrawText(&tKb, C2D_WithColor | C2D_AlignCenter, 160, 142, 0.5f, 0.58f, 0.58f, cWhiteP);
            C2D_DrawRectSolid(80, 186, 0, 160, 38, cRed);   C2D_DrawText(&tBk, C2D_WithColor | C2D_AlignCenter, 160, 196, 0.5f, 0.52f, 0.52f, cWhiteP);
        } else {
            C2D_DrawRectSolid(8, 8, 0, 304, 30, cCard);
            char disp[80]; snprintf(disp, sizeof(disp), "%s_", kbBuf);
            C2D_Text tIn; C2D_TextParse(&tIn, dynBuf, disp); C2D_TextOptimize(&tIn);
            C2D_DrawText(&tIn, C2D_WithColor, 14.0f, 15.0f, 0.5f, 0.46f, 0.46f, cWhiteP);

            for (int r = 0; r < 4; r++) {
                const char* src = maj ? rowsUp[r] : rowsLow[r];
                for (int c = 0; c < 10; c++) {
                    float kx = 5.0f + c * 31.0f, ky = 45.0f + r * 37.0f;
                    C2D_DrawRectSolid(kx, ky, 0, 29, 34, cKey);
                    char ch[2] = {src[c], '\0'};
                    C2D_Text tK; C2D_TextParse(&tK, dynBuf, ch); C2D_TextOptimize(&tK);
                    C2D_DrawText(&tK, C2D_WithColor | C2D_AlignCenter, kx + 14.5f, ky + 9.0f, 0.5f, 0.55f, 0.55f, cWhiteP);
                }
            }
            C2D_Text tMaj, tSpc, tDel, tCan, tOk;
            C2D_TextParse(&tMaj, dynBuf, "MAJ"); C2D_TextParse(&tSpc, dynBuf, "SPACE");
            C2D_TextParse(&tDel, dynBuf, "DEL"); C2D_TextParse(&tCan, dynBuf, "X"); C2D_TextParse(&tOk, dynBuf, "OK");
            C2D_TextOptimize(&tMaj); C2D_TextOptimize(&tSpc); C2D_TextOptimize(&tDel); C2D_TextOptimize(&tCan); C2D_TextOptimize(&tOk);

            C2D_DrawRectSolid(5, 195, 0, 50, 38, maj ? cBlue : cKey); C2D_DrawText(&tMaj, C2D_WithColor | C2D_AlignCenter, 30, 206, 0.5f, 0.48f, 0.48f, cWhiteP);
            C2D_DrawRectSolid(60, 195, 0, 95, 38, cKey);               C2D_DrawText(&tSpc, C2D_WithColor | C2D_AlignCenter, 107.5f, 206, 0.5f, 0.48f, 0.48f, cWhiteP);
            C2D_DrawRectSolid(160, 195, 0, 50, 38, cOrange);           C2D_DrawText(&tDel, C2D_WithColor | C2D_AlignCenter, 185, 206, 0.5f, 0.48f, 0.48f, cWhiteP);
            C2D_DrawRectSolid(215, 195, 0, 47, 38, cRed);              C2D_DrawText(&tCan, C2D_WithColor | C2D_AlignCenter, 238.5f, 206, 0.5f, 0.52f, 0.52f, cWhiteP);
            C2D_DrawRectSolid(267, 195, 0, 48, 38, cGreen);            C2D_DrawText(&tOk, C2D_WithColor | C2D_AlignCenter, 291, 206, 0.5f, 0.52f, 0.52f, cWhiteP);
        }

        C3D_FrameEnd(0);
    }

    disconnectFICS();
    if (SOC_buffer) { socExit(); free(SOC_buffer); }
    C2D_TextBufDelete(dynBuf);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
