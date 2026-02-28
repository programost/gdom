#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <time.h>

#define FIELD_WIDTH  40
#define FIELD_HEIGHT 30

#define OBJ_WIDTH  3
#define OBJ_HEIGHT 3
static const char *obj_art[OBJ_HEIGHT] = {
    " O ",
    "/|\\",
    "/ \\"
};

#define MAX_MONSTERS 20
#define MAX_BULLETS 20
#define MAX_WALLS 8
#define MIN_WALL_DISTANCE 2
#define MAX_AMMO 8
#define RELOAD_TIME 2

typedef struct {
    int x, y;
    int width, height;
    const char **art;
} Object;

typedef struct {
    int x, y;
} Monster;

typedef struct {
    int x, y;
    int dx, dy;
    int active;
} Bullet;

static char field[FIELD_HEIGHT][FIELD_WIDTH + 1];
static int walls[FIELD_HEIGHT][FIELD_WIDTH] = {0};
static Monster monsters[MAX_MONSTERS];
static int monster_count = 5;
static Bullet bullets[MAX_BULLETS];
static Object player;
static int last_dx = 0, last_dy = -1;
static int exit_x, exit_y;

static int ammo = MAX_AMMO;
static time_t reload_start = 0;
static int turn = 0;

void init_field(void) {
    for (int i = 0; i < FIELD_HEIGHT; i++) {
        for (int j = 0; j < FIELD_WIDTH; j++) {
            field[i][j] = ' ';
        }
        field[i][FIELD_WIDTH] = '\0';
    }
}

void place_walls(void) {
    for (int i = 0; i < FIELD_HEIGHT; i++) {
        for (int j = 0; j < FIELD_WIDTH; j++) {
            if (walls[i][j]) field[i][j] = '#';
        }
    }
}

void place_monsters(void) {
    for (int i = 0; i < monster_count; i++) {
        int x = monsters[i].x, y = monsters[i].y;
        if (x >= 0 && x < FIELD_WIDTH && y >= 0 && y < FIELD_HEIGHT) {
            field[y][x] = 'M';
        }
    }
}

void place_bullets(void) {
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (bullets[i].active) {
            int x = bullets[i].x, y = bullets[i].y;
            if (x >= 0 && x < FIELD_WIDTH && y >= 0 && y < FIELD_HEIGHT) {
                field[y][x] = '*';
            }
        }
    }
}

void place_exit(void) {
    if (exit_x >= 0 && exit_x < FIELD_WIDTH && exit_y >= 0 && exit_y < FIELD_HEIGHT) {
        field[exit_y][exit_x] = 'E';
    }
}

void place_object(const Object *obj) {
    for (int row = 0; row < obj->height; row++) {
        int fy = obj->y + row;
        if (fy < 0 || fy >= FIELD_HEIGHT) continue;
        for (int col = 0; col < obj->width; col++) {
            int fx = obj->x + col;
            if (fx < 0 || fx >= FIELD_WIDTH) continue;
            char ch = obj->art[row][col];
            if (ch != ' ') {
                field[fy][fx] = ch;
            }
        }
    }
}

void place_weapon_indicator(void) {
    int ix = -1, iy = -1;
    char symbol = 0;
    if (last_dx == 1) {
        ix = player.x + player.width;
        iy = player.y + player.height / 2;
        symbol = '>';
    } else if (last_dx == -1) {
        ix = player.x - 1;
        iy = player.y + player.height / 2;
        symbol = '<';
    } else if (last_dy == -1) {
        ix = player.x + player.width / 2;
        iy = player.y - 1;
        symbol = '^';
    } else if (last_dy == 1) {
        ix = player.x + player.width / 2;
        iy = player.y + player.height;
        symbol = 'v';
    }
    if (symbol != 0 && ix >= 0 && ix < FIELD_WIDTH && iy >= 0 && iy < FIELD_HEIGHT) {
        if (field[iy][ix] == ' ') {
            field[iy][ix] = symbol;
        }
    }
}

void draw_field(void) {
    printf("\033[2J\033[H");
    printf("+");
    for (int j = 0; j < FIELD_WIDTH; j++) printf("-");
    printf("+\n");
    for (int i = 0; i < FIELD_HEIGHT; i++) {
        printf("|");
        for (int j = 0; j < FIELD_WIDTH; j++) {
            printf("%c", field[i][j]);
        }
        printf("|\n");
    }
    printf("+");
    for (int j = 0; j < FIELD_WIDTH; j++) printf("-");
    printf("+\n");

    if (reload_start != 0) {
        time_t now = time(NULL);
        int remaining = RELOAD_TIME - (now - reload_start);
        if (remaining < 0) remaining = 0;
        printf("Ammo: RELOADING (%d s left)   \n", remaining);
    } else {
        printf("Ammo: %d/%d                   \n", ammo, MAX_AMMO);
    }
    printf("WASD/стрелки - движение, G - стрельба, Q - выход\n");
    printf("Монстры двигаются медленнее (через ход)\n");
    fflush(stdout);
}

struct termios orig_termios;

void disable_raw_mode(void) {
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
}

void enable_raw_mode(void) {
    tcgetattr(STDIN_FILENO, &orig_termios);
    atexit(disable_raw_mode);
    struct termios raw = orig_termios;
    raw.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
}

char getch(void) {
    char c = 0;
    read(STDIN_FILENO, &c, 1);
    return c;
}

char get_direction(void) {
    char c = getch();
    if (c == 'w' || c == 'a' || c == 's' || c == 'd' || c == 'q' || c == 'g') {
        return c;
    }
    if (c == 27) {
        char seq[2];
        if (read(STDIN_FILENO, &seq[0], 1) != 1) return 0;
        if (read(STDIN_FILENO, &seq[1], 1) != 1) return 0;
        if (seq[0] == '[') {
            switch (seq[1]) {
                case 'A': return 'w';
                case 'B': return 's';
                case 'C': return 'd';
                case 'D': return 'a';
                default: return 0;
            }
        }
    }
    return 0;
}

int is_wall(int x, int y) {
    if (x < 0 || x >= FIELD_WIDTH || y < 0 || y >= FIELD_HEIGHT) return 1;
    return walls[y][x];
}

int player_collides_with_monsters(void) {
    for (int i = 0; i < monster_count; i++) {
        int mx = monsters[i].x, my = monsters[i].y;
        if (mx >= player.x && mx < player.x + player.width &&
            my >= player.y && my < player.y + player.height) {
            return 1;
        }
    }
    return 0;
}

int player_reached_exit(void) {
    return (exit_x >= player.x && exit_x < player.x + player.width &&
            exit_y >= player.y && exit_y < player.y + player.height);
}

int can_move_player(int new_x, int new_y) {
    if (new_x < 0 || new_x + player.width > FIELD_WIDTH) return 0;
    if (new_y < 0 || new_y + player.height > FIELD_HEIGHT) return 0;
    for (int row = 0; row < player.height; row++) {
        for (int col = 0; col < player.width; col++) {
            if (is_wall(new_x + col, new_y + row)) return 0;
        }
    }
    return 1;
}

int cell_free_for_monster(int x, int y, int ignore_idx) {
    if (is_wall(x, y)) return 0;
    for (int i = 0; i < monster_count; i++) {
        if (i == ignore_idx) continue;
        if (monsters[i].x == x && monsters[i].y == y) return 0;
    }
    return 1;
}

void move_monsters(void) {
    if (turn % 2 != 0) return;
    for (int i = 0; i < monster_count; i++) {
        int dx = 0, dy = 0;
        int mx = monsters[i].x, my = monsters[i].y;
        int px = player.x + player.width/2;
        int py = player.y + player.height/2;
        if (px > mx) dx = 1;
        else if (px < mx) dx = -1;
        else if (py > my) dy = 1;
        else if (py < my) dy = -1;
        if (dx != 0) {
            int nx = mx + dx, ny = my;
            if (cell_free_for_monster(nx, ny, i)) {
                monsters[i].x = nx;
                continue;
            }
        }
        if (dy != 0) {
            int nx = mx, ny = my + dy;
            if (cell_free_for_monster(nx, ny, i)) {
                monsters[i].y = ny;
            }
        }
    }
}

void update_bullets(void) {
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!bullets[i].active) continue;
        int nx = bullets[i].x + bullets[i].dx;
        int ny = bullets[i].y + bullets[i].dy;
        if (nx < 0 || nx >= FIELD_WIDTH || ny < 0 || ny >= FIELD_HEIGHT) {
            bullets[i].active = 0;
            continue;
        }
        if (is_wall(nx, ny)) {
            bullets[i].active = 0;
            continue;
        }
        int hit = 0;
        for (int j = 0; j < monster_count; j++) {
            // Проверка попадания в область 3x3 вокруг монстра (хитбокс)
            int mx = monsters[j].x, my = monsters[j].y;
            if (abs(nx - mx) <= 1 && abs(ny - my) <= 1) {
                monsters[j] = monsters[monster_count-1];
                monster_count--;
                bullets[i].active = 0;
                hit = 1;
                break;
            }
        }
        if (!hit) {
            bullets[i].x = nx;
            bullets[i].y = ny;
        }
    }
}

int fire_bullet(void) {
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!bullets[i].active) {
            bullets[i].x = player.x + player.width/2;
            bullets[i].y = player.y + player.height/2;
            bullets[i].dx = last_dx;
            bullets[i].dy = last_dy;
            bullets[i].active = 1;
            return 1; // пуля создана
        }
    }
    return 0; // нет места для пули
}

void generate_sparse_walls(void) {
    int placed = 0;
    int attempts = 0;
    int max_attempts = 10000;
    while (placed < MAX_WALLS && attempts < max_attempts) {
        int x = rand() % FIELD_WIDTH;
        int y = rand() % FIELD_HEIGHT;
        if (x >= player.x && x < player.x + player.width &&
            y >= player.y && y < player.y + player.height) continue;
        if (x == exit_x && y == exit_y) continue;
        int too_close = 0;
        for (int i = 0; i < FIELD_HEIGHT && !too_close; i++) {
            for (int j = 0; j < FIELD_WIDTH && !too_close; j++) {
                if (walls[i][j]) {
                    int dx = abs(j - x);
                    int dy = abs(i - y);
                    if (dx < MIN_WALL_DISTANCE && dy < MIN_WALL_DISTANCE) {
                        too_close = 1;
                    }
                }
            }
        }
        if (too_close) {
            attempts++;
            continue;
        }
        walls[y][x] = 1;
        placed++;
        attempts = 0;
    }
}

void init_level(void) {
    for (int i = 0; i < FIELD_HEIGHT; i++) {
        for (int j = 0; j < FIELD_WIDTH; j++) {
            walls[i][j] = 0;
        }
    }
    generate_sparse_walls();
}

void init_monsters(void) {
    int placed = 0;
    while (placed < monster_count) {
        int x = rand() % FIELD_WIDTH;
        int y = rand() % FIELD_HEIGHT;
        if (is_wall(x, y)) continue;
        if (x >= player.x && x < player.x + player.width &&
            y >= player.y && y < player.y + player.height) continue;
        int ok = 1;
        for (int i = 0; i < placed; i++) {
            if (monsters[i].x == x && monsters[i].y == y) {
                ok = 0;
                break;
            }
        }
        if (ok) {
            monsters[placed].x = x;
            monsters[placed].y = y;
            placed++;
        }
    }
}

void init_exit(void) {
    int attempts = 0;
    do {
        exit_x = rand() % FIELD_WIDTH;
        exit_y = rand() % FIELD_HEIGHT;
        attempts++;
        if (attempts > 10000) {
            exit_x = FIELD_WIDTH - 2;
            exit_y = FIELD_HEIGHT - 2;
            break;
        }
    } while (is_wall(exit_x, exit_y) ||
             (exit_x >= player.x && exit_x < player.x + player.width &&
              exit_y >= player.y && exit_y < player.y + player.height));
}

void update_reload(void) {
    if (reload_start != 0) {
        time_t now = time(NULL);
        if (now - reload_start >= RELOAD_TIME) {
            ammo = MAX_AMMO;
            reload_start = 0;
        }
    }
}

int main() {
    srand(time(NULL));
    player = (Object){
        .x = FIELD_WIDTH / 2 - OBJ_WIDTH / 2,
        .y = FIELD_HEIGHT / 2 - OBJ_HEIGHT / 2,
        .width = OBJ_WIDTH,
        .height = OBJ_HEIGHT,
        .art = obj_art
    };
    if (player.x < 0) player.x = 0;
    if (player.y < 0) player.y = 0;
    if (player.x + player.width > FIELD_WIDTH) player.x = FIELD_WIDTH - player.width;
    if (player.y + player.height > FIELD_HEIGHT) player.y = FIELD_HEIGHT - player.height;

    enable_raw_mode();
    init_level();
    while (is_wall(player.x, player.y) || is_wall(player.x+player.width-1, player.y+player.height-1)) {
        player.x = rand() % (FIELD_WIDTH - player.width);
        player.y = rand() % (FIELD_HEIGHT - player.height);
    }
    init_exit();
    init_monsters();

    for (int i = 0; i < MAX_BULLETS; i++) bullets[i].active = 0;

    while (1) {
        update_reload();
        turn++;

        init_field();
        place_walls();
        place_monsters();
        place_bullets();
        place_exit();
        place_object(&player);
        place_weapon_indicator();
        draw_field();

        char cmd = get_direction();
        if (cmd == 'q') break;

        if (cmd == 'g') {
            if (reload_start == 0 && ammo > 0) {
                if (fire_bullet()) {
                    ammo--;
                    if (ammo == 0) reload_start = time(NULL);
                }
                // Двигаем пули сразу после выстрела (в том же ходу)
                update_bullets();
            }
            // После выстрела пропускаем движение игрока и монстров
            continue;
        }

        // Обработка движения
        int dx = 0, dy = 0;
        switch (cmd) {
            case 'w': dy = -1; break;
            case 's': dy =  1; break;
            case 'a': dx = -1; break;
            case 'd': dx =  1; break;
            default: continue;
        }

        int new_x = player.x + dx;
        int new_y = player.y + dy;

        if (can_move_player(new_x, new_y)) {
            player.x = new_x;
            player.y = new_y;
            if (dx != 0 || dy != 0) {
                last_dx = dx;
                last_dy = dy;
            }
        }

        if (player_reached_exit()) {
            printf("\033[2J\033[HYOU ESCAPED! Victory!\n");
            break;
        }

        if (player_collides_with_monsters()) {
            printf("\033[2J\033[HGAME OVER! You were caught!\n");
            break;
        }

        move_monsters();

        if (player_collides_with_monsters()) {
            printf("\033[2J\033[HGAME OVER! You were caught!\n");
            break;
        }

        update_bullets();

        if (monster_count == 0) {
            printf("\033[2J\033[HAll monsters defeated! Now find the exit!\n");
        }
    }

    disable_raw_mode();
    return 0;
}