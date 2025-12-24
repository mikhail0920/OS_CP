#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zmq.h>

#define MAX_GAMES 128
#define MAX_NAME 64
#define SIZE 10

typedef enum { CELL_EMPTY=0, CELL_SHIP=1, CELL_HIT=2, CELL_MISS=3 } Cell;

typedef struct {
    char name[MAX_NAME];
    int ready; // поставил ли корабли
    Cell board[SIZE][SIZE];
    int ships_remaining; // количество палуб остающихся
} Player;

typedef struct {
    char id[MAX_NAME];
    int has_p1;
    int has_p2;
    Player p1;
    Player p2;
    int turn; // 1 -> p1 turn, 2 -> p2 turn
    int started;
} Game;

static Game games[MAX_GAMES];

void init_games() {
    for (int i=0;i<MAX_GAMES;i++) games[i].id[0]=0;
    srand((unsigned)time(NULL));
}

Game* find_game(const char *id) {
    for (int i=0;i<MAX_GAMES;i++) if (games[i].id[0] && strcmp(games[i].id,id)==0) return &games[i];
    return NULL;
}

Game* create_game(const char *id) {
    if (find_game(id)) return NULL;
    for (int i=0;i<MAX_GAMES;i++) {
        if (games[i].id[0]==0) {
            strncpy(games[i].id, id, MAX_NAME-1);
            games[i].id[MAX_NAME-1]=0;
            games[i].has_p1 = games[i].has_p2 = 0;
            games[i].started = 0;
            return &games[i];
        }
    }
    return NULL;
}

void clear_board(Cell b[SIZE][SIZE]) {
    for (int r=0;r<SIZE;r++) for (int c=0;c<SIZE;c++) b[r][c] = CELL_EMPTY;
}

int valid_place(Cell b[SIZE][SIZE], int r, int c, int dir, int len) {
    if (dir==0) {
        if (c+len > SIZE) return 0;
        for (int j=c;j<c+len;j++) if (b[r][j]!=CELL_EMPTY) return 0;
        return 1;
    } else {
        if (r+len > SIZE) return 0;
        for (int i=r;i<r+len;i++) if (b[i][c]!=CELL_EMPTY) return 0;
        return 1;
    }
}

void place_ship(Cell b[SIZE][SIZE], int r, int c, int dir, int len) {
    if (dir==0) {
        for (int j=c;j<c+len;j++) b[r][j] = CELL_SHIP;
    } else {
        for (int i=r;i<r+len;i++) b[i][c] = CELL_SHIP;
    }
}

void autoplace_player(Player *p) {
    int ships[] = {5,4,3,3,2};
    clear_board(p->board);
    for (int s=0;s<5;s++) {
        int len = ships[s];
        int tries = 0;
        while (1) {
            int r = rand()%SIZE;
            int c = rand()%SIZE;
            int dir = rand()%2;
            if (valid_place(p->board, r, c, dir, len)) {
                place_ship(p->board, r, c, dir, len);
                break;
            }
            if (++tries > 5000) {
                clear_board(p->board);
                s = -1; 
                break;
            }
        }
    }
    int cnt=0;
    for (int i=0;i<SIZE;i++) for (int j=0;j<SIZE;j++) if (p->board[i][j]==CELL_SHIP) cnt++;
    p->ships_remaining = cnt;
    p->ready = 1;
}

char* list_games_str() {
    static char buf[8192];
    buf[0]=0;
    int first=1;
    for (int i=0;i<MAX_GAMES;i++) {
        if (games[i].id[0]) {
            if (!first) strncat(buf, ",", sizeof(buf)-strlen(buf)-1);
            strncat(buf, games[i].id, sizeof(buf)-strlen(buf)-1);
            first=0;
        }
    }
    return buf;
}

Game* join_or_assign(Game *g, const char *player_name, int *slot) {
    if (!g->has_p1) {
        g->has_p1 = 1;
        strncpy(g->p1.name, player_name, MAX_NAME-1);
        g->p1.name[MAX_NAME-1]=0;
        g->p1.ready = 0;
        clear_board(g->p1.board);
        g->p1.ships_remaining = 0;
        *slot = 1;
        return g;
    } else if (!g->has_p2) {
        if (strcmp(g->p1.name, player_name)==0) return NULL;
        g->has_p2 = 1;
        strncpy(g->p2.name, player_name, MAX_NAME-1);
        g->p2.name[MAX_NAME-1]=0;
        g->p2.ready = 0;
        clear_board(g->p2.board);
        g->p2.ships_remaining = 0;
        *slot = 2;
        return g;
    } else {
        if (strcmp(g->p1.name, player_name)==0) { *slot=1; return g; }
        if (strcmp(g->p2.name, player_name)==0) { *slot=2; return g; }
        return NULL;
    }
}

int in_bounds(int r, int c) { return r>=0 && r<SIZE && c>=0 && c<SIZE; }

char* fire(Game *g, int slot, int r, int c) {
    Player *att = (slot==1) ? &g->p1 : &g->p2;
    Player *def = (slot==1) ? &g->p2 : &g->p1;
    static char ans[256];
    if (!g->started) { snprintf(ans,sizeof(ans),"ERROR:Game not started"); return ans; }
    if (!in_bounds(r,c)) { snprintf(ans,sizeof(ans),"ERROR:Out of bounds"); return ans; }
    if (def->board[r][c] == CELL_HIT || def->board[r][c] == CELL_MISS) {
        snprintf(ans,sizeof(ans),"ERROR:Already fired here");
        return ans;
    }
    if (def->board[r][c] == CELL_SHIP) {
        def->board[r][c] = CELL_HIT;
        def->ships_remaining--;
        int still_part = 0;
        int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
        for (int d=0; d<4; d++) {
            int rr = r + dirs[d][0], cc = c + dirs[d][1];
            if (in_bounds(rr,cc) && def->board[rr][cc] == CELL_SHIP) { still_part = 1; break; }
        }
        if (!still_part) {
            int more = 0;
            // check row left
            for (int cc = c-1; cc>=0; cc--) { if (def->board[r][cc]==CELL_SHIP) { more=1; break; } if (def->board[r][cc]==CELL_EMPTY||def->board[r][cc]==CELL_MISS) break; }
            // check row right
            for (int cc = c+1; cc<SIZE && !more; cc++) { if (def->board[r][cc]==CELL_SHIP) { more=1; break; } if (def->board[r][cc]==CELL_EMPTY||def->board[r][cc]==CELL_MISS) break; }
            // check column up
            for (int rr = r-1; rr>=0 && !more; rr--) { if (def->board[rr][c]==CELL_SHIP) { more=1; break; } if (def->board[rr][c]==CELL_EMPTY||def->board[rr][c]==CELL_MISS) break; }
            // check column down
            for (int rr = r+1; rr<SIZE && !more; rr++) { if (def->board[rr][c]==CELL_SHIP) { more=1; break; } if (def->board[rr][c]==CELL_EMPTY||def->board[rr][c]==CELL_MISS) break; }
            if (!more) {
                if (def->ships_remaining == 0) {
                    snprintf(ans,sizeof(ans),"OK:WIN");
                    return ans;
                } else {
                    snprintf(ans,sizeof(ans),"OK:SUNK");
                    return ans;
                }
            } else {
                if (def->ships_remaining == 0) {
                    snprintf(ans,sizeof(ans),"OK:WIN");
                    return ans;
                } else {
                    snprintf(ans,sizeof(ans),"OK:HIT");
                    return ans;
                }
            }
        } else {
            if (def->ships_remaining == 0) {
                snprintf(ans,sizeof(ans),"OK:WIN");
                return ans;
            } else {
                snprintf(ans,sizeof(ans),"OK:HIT");
                return ans;
            }
        }
    } else {
        def->board[r][c] = CELL_MISS;
        snprintf(ans,sizeof(ans),"OK:MISS");
        return ans;
    }
}

char* status_str(Game *g, int slot) {
    static char buf[8192];
    buf[0]=0;
    Player *p = (slot==1)? &g->p1 : &g->p2;
    Player *o = (slot==1)? &g->p2 : &g->p1;
    strncat(buf, "OK:OWN\n", sizeof(buf)-strlen(buf)-1);
    for (int i=0;i<SIZE;i++) {
        for (int j=0;j<SIZE;j++) {
            char ch='.';
            if (p->board[i][j]==CELL_EMPTY) ch='.';
            else if (p->board[i][j]==CELL_SHIP) ch='S';
            else if (p->board[i][j]==CELL_HIT) ch='X';
            else if (p->board[i][j]==CELL_MISS) ch='o';
            int len = strlen(buf);
            if (len < (int)sizeof(buf)-2) {
                buf[len]=ch; buf[len+1]=0;
            }
        }
        strncat(buf, "\n", sizeof(buf)-strlen(buf)-1);
    }
    strncat(buf, "ENEMY\n", sizeof(buf)-strlen(buf)-1);
    for (int i=0;i<SIZE;i++) {
        for (int j=0;j<SIZE;j++) {
            char ch='.';
            if (o->board[i][j]==CELL_HIT) ch='X';
            else if (o->board[i][j]==CELL_MISS) ch='o';
            int len = strlen(buf);
            if (len < (int)sizeof(buf)-2) {
                buf[len]=ch; buf[len+1]=0;
            }
        }
        strncat(buf, "\n", sizeof(buf)-strlen(buf)-1);
    }
    char meta[256];
    snprintf(meta, sizeof(meta), "TURN:%d STARTED:%d P1:%s(%s) P2:%s(%s)\n",
             g->turn, g->started,
             g->has_p1?g->p1.name:"-", g->has_p1?(g->p1.ready?"ready":"not_ready"):"-",
             g->has_p2?g->p2.name:"-", g->has_p2?(g->p2.ready?"ready":"not_ready"):"-");
    strncat(buf, meta, sizeof(buf)-strlen(buf)-1);
    return buf;
}

int main() {
    init_games();
    void *ctx = zmq_ctx_new();
    void *sock = zmq_socket(ctx, ZMQ_REP);
    if (zmq_bind(sock, "tcp://*:5555")!=0) {
        fprintf(stderr,"Bind failed\n"); return 1;
    }
    printf("Battleship server on tcp://*:5555\n");
    char buffer[4096];
    while (1) {
        int n = zmq_recv(sock, buffer, sizeof(buffer)-1, 0);
        if (n == -1) break;
        buffer[n]=0;
        char *cmd = strtok(buffer, ":");
        if (!cmd) { zmq_send(sock, "ERROR:Bad command", strlen("ERROR:Bad command"), 0); continue; }
        if (strcmp(cmd,"CREATE_GAME")==0) {
            char *gid = strtok(NULL, ":");
            if (!gid) { zmq_send(sock, "ERROR:Missing game id", strlen("ERROR:Missing game id"),0); continue; }
            if (create_game(gid)==NULL) {
                char resp[128]; snprintf(resp,sizeof(resp),"ERROR:Game '%s' exists or full", gid);
                zmq_send(sock, resp, strlen(resp), 0);
            } else {
                char resp[128]; snprintf(resp,sizeof(resp),"OK:Game '%s' created", gid);
                zmq_send(sock, resp, strlen(resp), 0);
            }
        } else if (strcmp(cmd,"LIST_GAMES")==0) {
            char *lst = list_games_str();
            char resp[8192];
            snprintf(resp, sizeof(resp), "OK:%s", lst);
            zmq_send(sock, resp, strlen(resp), 0);
        } else if (strcmp(cmd,"JOIN_GAME")==0) {
            char *gid = strtok(NULL, ":");
            char *pname = strtok(NULL, ":");
            if (!gid || !pname) { zmq_send(sock, "ERROR:Missing args for JOIN_GAME", strlen("ERROR:Missing args for JOIN_GAME"), 0); continue; }
            Game *g = find_game(gid);
            if (!g) { zmq_send(sock, "ERROR:Game not found", strlen("ERROR:Game not found"), 0); continue; }
            int slot=0;
            Game *res = join_or_assign(g, pname, &slot);
            if (!res) { zmq_send(sock, "ERROR:Game full or name conflict", strlen("ERROR:Game full or name conflict"), 0); continue; }
            if (g->has_p1 && g->has_p2 && g->p1.ready && g->p2.ready) {
                g->started = 1;
                if (g->turn!=1 && g->turn!=2) g->turn = (rand()%2)+1;
            }
            char resp[128];
            snprintf(resp, sizeof(resp), "OK:Joined as slot %d", slot);
            zmq_send(sock, resp, strlen(resp), 0);
        } else if (strcmp(cmd,"AUTO_PLACE")==0) {
            char *gid = strtok(NULL, ":");
            char *pname = strtok(NULL, ":");
            if (!gid || !pname) { zmq_send(sock, "ERROR:Missing args for AUTO_PLACE", strlen("ERROR:Missing args for AUTO_PLACE"), 0); continue; }
            Game *g = find_game(gid);
            if (!g) { zmq_send(sock, "ERROR:Game not found", strlen("ERROR:Game not found"), 0); continue; }
            int slot = 0;
            if (g->has_p1 && strcmp(g->p1.name, pname)==0) slot=1;
            else if (g->has_p2 && strcmp(g->p2.name, pname)==0) slot=2;
            else { zmq_send(sock, "ERROR:Player not in game", strlen("ERROR:Player not in game"), 0); continue; }
            Player *p = (slot==1)? &g->p1 : &g->p2;
            autoplace_player(p);
            if (g->has_p1 && g->has_p2 && g->p1.ready && g->p2.ready) {
                g->started = 1;
                if (g->turn!=1 && g->turn!=2) g->turn = (rand()%2)+1;
            }
            zmq_send(sock, "OK:Auto-placed ships", strlen("OK:Auto-placed ships"), 0);
        } else if (strcmp(cmd,"FIRE")==0) {
            char *gid = strtok(NULL, ":");
            char *pname = strtok(NULL, ":");
            char *rs = strtok(NULL, ":");
            char *cs = strtok(NULL, ":");
            if (!gid || !pname || !rs || !cs) { zmq_send(sock, "ERROR:Missing args for FIRE", strlen("ERROR:Missing args for FIRE"), 0); continue; }
            Game *g = find_game(gid);
            if (!g) { zmq_send(sock, "ERROR:Game not found", strlen("ERROR:Game not found"), 0); continue; }
            int slot = 0;
            if (g->has_p1 && strcmp(g->p1.name, pname)==0) slot=1;
            else if (g->has_p2 && strcmp(g->p2.name, pname)==0) slot=2;
            else { zmq_send(sock, "ERROR:Player not in game", strlen("ERROR:Player not in game"), 0); continue; }
            if (!g->started) { zmq_send(sock, "ERROR:Game not started", strlen("ERROR:Game not started"), 0); continue; }
            if ((g->turn==1 && slot!=1) || (g->turn==2 && slot!=2)) {
                zmq_send(sock, "OK:NOT_YOUR_TURN", strlen("OK:NOT_YOUR_TURN"), 0); continue;
            }
            int r = atoi(rs);
            int c = atoi(cs);
            char *res = fire(g, slot, r, c);
            if (strncmp(res, "OK:MISS",7)==0) {
                g->turn = (slot==1)?2:1;
            } else if (strncmp(res, "OK:WIN",6)==0) {
                g->started = 0; // game over
            } else {
            }
            zmq_send(sock, res, strlen(res), 0);
        } else if (strcmp(cmd,"STATUS")==0) {
            char *gid = strtok(NULL, ":");
            char *pname = strtok(NULL, ":");
            if (!gid || !pname) { zmq_send(sock, "ERROR:Missing args for STATUS", strlen("ERROR:Missing args for STATUS"), 0); continue; }
            Game *g = find_game(gid);
            if (!g) { zmq_send(sock, "ERROR:Game not found", strlen("ERROR:Game not found"), 0); continue; }
            int slot = 0;
            if (g->has_p1 && strcmp(g->p1.name, pname)==0) slot=1;
            else if (g->has_p2 && strcmp(g->p2.name, pname)==0) slot=2;
            else { zmq_send(sock, "ERROR:Player not in game", strlen("ERROR:Player not in game"), 0); continue; }
            char *s = status_str(g, slot);
            zmq_send(sock, s, strlen(s), 0);
        } else if (strcmp(cmd,"EXIT")==0) {
            zmq_send(sock, "OK:Bye", strlen("OK:Bye"), 0);
        } else {
            zmq_send(sock, "ERROR:Unknown command", strlen("ERROR:Unknown command"), 0);
        }
    }
    zmq_close(sock);
    zmq_ctx_destroy(ctx);
    return 0;
}
