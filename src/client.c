#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zmq.h>
#include <ncurses.h>
#include <unistd.h>

#define SIZE 10
#define BUF 8192

typedef enum { P_NONE=0, P_STATUS, P_FIRE, P_OTHER } PendingKind;

static void draw_boards(WINDOW *win, char own[SIZE][SIZE], char ene[SIZE][SIZE],
                        int cursor_r, int cursor_c, int myturn, const char *meta, const char *msg) {
    werase(win);
    box(win, 0, 0);
    mvwprintw(win, 0, 2, " Battleship (TUI) ");
    int starty = 1, startx = 2;
    mvwprintw(win, starty-1, startx, "Own:");
    for (int i=0;i<SIZE;i++) {
        for (int j=0;j<SIZE;j++) {
            int y = starty + i;
            int x = startx + j*2;
            char ch = own[i][j];
            mvwaddch(win, y, x, ch);
        }
    }
    int ex = startx + SIZE*2 + 6;
    mvwprintw(win, starty-1, ex, "Enemy:");
    for (int i=0;i<SIZE;i++) {
        for (int j=0;j<SIZE;j++) {
            int y = starty + i;
            int x = ex + j*2;
            char ch = ene[i][j];
            mvwaddch(win, y, x, ch);
        }
    }
    int cy = starty + cursor_r;
    int cx = ex + cursor_c*2;
    if (myturn) {
        wattron(win, A_REVERSE);
        mvwaddch(win, cy, cx, ene[cursor_r][cursor_c]);
        wattroff(win, A_REVERSE);
    } else {
        wattron(win, A_UNDERLINE);
        mvwaddch(win, cy, cx, ene[cursor_r][cursor_c]);
        wattroff(win, A_UNDERLINE);
    }
    int ly = starty + SIZE + 1;
    mvwprintw(win, ly, startx, "Legend: S - ship, X - hit, o - miss, . - unknown/empty");
    mvwprintw(win, ly+1, startx, "Keys: arrows - move, SPACE - fire, p - auto-place, r - refresh, q - quit");
    mvwprintw(win, ly+3, startx, "Meta: %s", meta ? meta : "-");
    mvwprintw(win, ly+4, startx, "Msg: %s", msg ? msg : "-");
    wrefresh(win);
}

// parse status reply into arrays; returns 0 on success, -1 on failure
static int parse_status(const char *resp, char own[SIZE][SIZE], char ene[SIZE][SIZE],
                        int *turn, int *started, char *meta, int meta_len) {
    if (!resp) return -1;
    const char *p = resp;
    if (strncmp(p, "OK:", 3) == 0) p += 3;
    if (strncmp(p, "OWN\n", 4) != 0) return -1;
    p += 4;
    for (int i=0;i<SIZE;i++) {
        for (int j=0;j<SIZE;j++) {
            if (!*p) return -1;
            own[i][j] = *p++;
        }
        if (*p=='\n') p++;
    }
    if (strncmp(p, "ENEMY\n", 6) != 0) return -1;
    p += 6;
    for (int i=0;i<SIZE;i++) {
        for (int j=0;j<SIZE;j++) {
            if (!*p) return -1;
            ene[i][j] = *p++;
        }
        if (*p=='\n') p++;
    }
    if (!*p) { meta[0]=0; *turn=0; *started=0; return 0; }
    strncpy(meta, p, meta_len-1);
    meta[meta_len-1]=0;
    const char *q = strstr(meta, "TURN:");
    if (q) *turn = atoi(q+5); else *turn = 0;
    q = strstr(meta, "STARTED:");
    if (q) *started = atoi(q+8); else *started = 0;
    return 0;
}

int main() {
    void *ctx = zmq_ctx_new();
    void *req = zmq_socket(ctx, ZMQ_REQ);
    if (!req) { fprintf(stderr,"zmq socket failed\n"); return 1; }
    if (zmq_connect(req, "tcp://localhost:5555") != 0) {
        fprintf(stderr,"Failed to connect to server\n"); return 1;
    }

    char name[64]={0}, gid[64]={0};
    printf("Your name: ");
    if (!fgets(name, sizeof(name), stdin)) return 1;
    name[strcspn(name, "\n")] = 0;
    if (strlen(name)==0) { printf("Name required\n"); return 1; }

    while (1) {
        printf("1) Create game  2) Join game  3) List games  Choice: ");
        char choice[8];
        if (!fgets(choice, sizeof(choice), stdin)) return 1;
        int c = atoi(choice);
        if (c==1) {
            printf("Enter new game id: ");
            if (!fgets(gid, sizeof(gid), stdin)) return 1;
            gid[strcspn(gid, "\n")] = 0;
            if (strlen(gid)==0) { printf("Invalid id\n"); continue; }
            char cmd[256];
            snprintf(cmd, sizeof(cmd), "CREATE_GAME:%s", gid);
            zmq_send(req, cmd, strlen(cmd), 0);
            char buf[BUF];
            int n = zmq_recv(req, buf, BUF-1, 0);
            if (n>0) { buf[n]=0; printf("%s\n", buf); }
            snprintf(cmd, sizeof(cmd), "JOIN_GAME:%s:%s", gid, name);
            zmq_send(req, cmd, strlen(cmd), 0);
            n = zmq_recv(req, buf, BUF-1, 0);
            if (n>0) { buf[n]=0; printf("%s\n", buf); }
            break;
        } else if (c==2) {
            printf("Enter game id to join: ");
            if (!fgets(gid, sizeof(gid), stdin)) return 1;
            gid[strcspn(gid, "\n")] = 0;
            if (strlen(gid)==0) { printf("Invalid id\n"); continue; }
            char cmd[256];
            snprintf(cmd, sizeof(cmd), "JOIN_GAME:%s:%s", gid, name);
            zmq_send(req, cmd, strlen(cmd), 0);
            char buf[BUF];
            int n = zmq_recv(req, buf, BUF-1, 0);
            if (n>0) { buf[n]=0; printf("%s\n", buf); }
            break;
        } else if (c==3) {
            zmq_send(req, "LIST_GAMES", strlen("LIST_GAMES"), 0);
            char buf[BUF];
            int n = zmq_recv(req, buf, BUF-1, 0);
            if (n>0) { buf[n]=0; printf("%s\n", buf); }
        } else {
            printf("Unknown choice\n");
        }
    }

    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    WINDOW *win = newwin(30, 100, 0, 0);
    nodelay(win, TRUE); 
    keypad(win, TRUE);

    char own[SIZE][SIZE], ene[SIZE][SIZE];
    for (int i=0;i<SIZE;i++) for (int j=0;j<SIZE;j++) { own[i][j]='.'; ene[i][j]='.'; }
    int cursor_r = 0, cursor_c = 0;
    int turn = 0, started = 0;
    char meta[512] = "";
    char msg[256] = "";
    int myslot = 0;

    {
        char cmd[256];
        snprintf(cmd, sizeof(cmd), "AUTO_PLACE:%s:%s", gid, name);
        zmq_send(req, cmd, strlen(cmd), 0);
        int n = zmq_recv(req, msg, sizeof(msg)-1, 0);
        if (n>0) { msg[n]=0; /* store message */ }
        else strcpy(msg, "No response to AUTO_PLACE");
    }

    int pending = 0;
    PendingKind pending_kind = P_NONE;
    char pending_cmd[512] = "";

    {
        char sreq[256];
        snprintf(sreq, sizeof(sreq), "STATUS:%s:%s", gid, name);
        zmq_send(req, sreq, strlen(sreq), 0);
        int n = zmq_recv(req, msg, sizeof(msg)-1, 0);
        if (n>0) { msg[n]=0; parse_status(msg, own, ene, &turn, &started, meta, sizeof(meta)); }
    }

    const int STATUS_INTERVAL_MS = 800;
    struct timespec last_status;
    clock_gettime(CLOCK_MONOTONIC, &last_status);

    int quit = 0;
    while (!quit) {
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        long elapsed_ms = (now.tv_sec - last_status.tv_sec) * 1000 + (now.tv_nsec - last_status.tv_nsec) / 1000000;
        if (!pending && elapsed_ms >= STATUS_INTERVAL_MS) {
            char sreq[256];
            snprintf(sreq, sizeof(sreq), "STATUS:%s:%s", gid, name);
            if (zmq_send(req, sreq, strlen(sreq), 0) != -1) {
                pending = 1;
                pending_kind = P_STATUS;
                strncpy(pending_cmd, sreq, sizeof(pending_cmd)-1);
            }
            clock_gettime(CLOCK_MONOTONIC, &last_status);
        }

        zmq_pollitem_t items[] = { { req, 0, ZMQ_POLLIN, 0 } };
        int rc = zmq_poll(items, 1, 0); // timeout 0 -> non-blocking
        if (rc > 0 && (items[0].revents & ZMQ_POLLIN)) {
            char buf[BUF];
            int n = zmq_recv(req, buf, BUF-1, 0);
            if (n > 0) {
                buf[n]=0;
                if (pending_kind == P_STATUS) {
                    if (strncmp(buf, "OK:", 3) == 0) {
                        if (parse_status(buf, own, ene, &turn, &started, meta, sizeof(meta)) == 0) {
                            char *p1 = strstr(meta, "P1:");
                            char *p2 = strstr(meta, "P2:");
                            myslot = 0;
                            if (p1) { char tmp[128]={0}; sscanf(p1, "P1:%127[^,(]", tmp); if (strcmp(tmp, name)==0) myslot = 1; }
                            if (!myslot && p2) { char tmp[128]={0}; sscanf(p2, "P2:%127[^,(]", tmp); if (strcmp(tmp, name)==0) myslot = 2; }
                        }
                    } else {
                        strncpy(msg, buf, sizeof(msg)-1);
                    }
                } else if (pending_kind == P_FIRE) {
                    // responses: OK:HIT, OK:MISS, OK:SUNK, OK:WIN, OK:NOT_YOUR_TURN, ERROR:...
                    strncpy(msg, buf, sizeof(msg)-1);
                    if (strncmp(buf, "OK:HIT",6) == 0 || strncmp(buf, "OK:SUNK",7)==0 || strncmp(buf,"OK:WIN",6)==0) {
                        ene[cursor_r][cursor_c] = 'X';
                    } else if (strncmp(buf, "OK:MISS",7) == 0) {
                        ene[cursor_r][cursor_c] = 'o';
                    }
                } else {
                    strncpy(msg, buf, sizeof(msg)-1);
                }
            } else {
                strncpy(msg, "empty reply", sizeof(msg)-1);
            }
            pending = 0;
            pending_kind = P_NONE;
            pending_cmd[0]=0;
        }

        int ch = wgetch(win);
        if (ch != ERR) {
            if (ch == KEY_UP) { if (cursor_r>0) cursor_r--; }
            else if (ch == KEY_DOWN) { if (cursor_r<SIZE-1) cursor_r++; }
            else if (ch == KEY_LEFT) { if (cursor_c>0) cursor_c--; }
            else if (ch == KEY_RIGHT) { if (cursor_c<SIZE-1) cursor_c++; }
            else if (ch == 'q' || ch == 'Q') { quit = 1; break; }
            else if (ch == 'r' || ch == 'R') {
                if (!pending) {
                    char sreq[256];
                    snprintf(sreq, sizeof(sreq), "STATUS:%s:%s", gid, name);
                    if (zmq_send(req, sreq, strlen(sreq), 0) != -1) {
                        pending = 1; pending_kind = P_STATUS;
                        strncpy(pending_cmd, sreq, sizeof(pending_cmd)-1);
                    } else {
                        strncpy(msg, "Failed to send STATUS", sizeof(msg)-1);
                    }
                } else {
                    strncpy(msg, "Waiting for previous request...", sizeof(msg)-1);
                }
            }
            else if (ch == 'p' || ch == 'P') {
                if (!pending) {
                    char sreq[256];
                    snprintf(sreq, sizeof(sreq), "AUTO_PLACE:%s:%s", gid, name);
                    if (zmq_send(req, sreq, strlen(sreq), 0) != -1) {
                        pending = 1; pending_kind = P_OTHER;
                        strncpy(pending_cmd, sreq, sizeof(pending_cmd)-1);
                    } else strncpy(msg, "Failed to send AUTO_PLACE", sizeof(msg)-1);
                } else strncpy(msg, "Waiting for previous request...", sizeof(msg)-1);
            }
            else if (ch == ' ') {
                if (!pending) {
                    int myturn = 0;
                    if (started && myslot != 0) {
                        if ((turn==1 && myslot==1) || (turn==2 && myslot==2)) myturn = 1;
                    }
                    if (!myturn) {
                        strncpy(msg, "Not your turn", sizeof(msg)-1);
                    } else {
                        char sreq[256];
                        snprintf(sreq, sizeof(sreq), "FIRE:%s:%s:%d:%d", gid, name, cursor_r, cursor_c);
                        if (zmq_send(req, sreq, strlen(sreq), 0) != -1) {
                            pending = 1; pending_kind = P_FIRE;
                            strncpy(pending_cmd, sreq, sizeof(pending_cmd)-1);
                        } else strncpy(msg, "Failed to send FIRE", sizeof(msg)-1);
                    }
                } else {
                    strncpy(msg, "Waiting for previous request...", sizeof(msg)-1);
                }
            }
        }

        int myturn_flag = (started && myslot!=0 && ((turn==1 && myslot==1) || (turn==2 && myslot==2)));
        draw_boards(win, own, ene, cursor_r, cursor_c, myturn_flag, meta, msg);

        usleep(50 * 1000);
    }

    if (!pending) {
        zmq_send(req, "EXIT", strlen("EXIT"), 0);
        char buf[128];
        int n = zmq_recv(req, buf, sizeof(buf)-1, 0);
        (void)n;
    }

    delwin(win);
    endwin();
    zmq_close(req);
    zmq_ctx_destroy(ctx);
    return 0;
}
