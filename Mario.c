/*
 * ============================================================================
 * Project:     Terminal Mario with ASCII Sprites, Goombas & Konami Easter Egg
 * Author:      Brennan Metz (Bmetz365)
 * Description: Side-scrolling terminal platformer featuring multi-line ASCII
 *              sprites, parallax sky clouds and distant mountains, jumping
 *              animations with input buffering, patrol Goomba enemies with
 *              stomp/squish mechanics, AABB collision, Star power-ups, a
 *              hidden Konami Code Fire Mario mode, session high-score
 *              tracking, a replay loop, and a castle goal.
 * ============================================================================
 */

#define _DEFAULT_SOURCE

#include <ncurses.h>
#include <unistd.h>
#include <stdlib.h>
#include <ctype.h>
#include <time.h>

// Screen & World Dimensions
#define SCREEN_WIDTH   76
#define SCREEN_HEIGHT  24
#define GROUND_ROW     20
#define MARIO_X        10
#define WIN_DISTANCE   240
#define CASTLE_SPAWN   (WIN_DISTANCE - 40)

// Entity Configurations
#define MAX_OBSTACLES  3
#define MAX_GOOMBAS    2
#define MAX_FIREBALLS  4
#define STAR_DURATION  120  // Frames of invincibility

// Sprite Dimensions
#define MARIO_W        3
#define MARIO_H        3
#define SUPER_MARIO_H  4
#define PIPE_W         4
#define PIPE_H         3
#define GOOMBA_W       4
#define GOOMBA_H       2
#define STAR_W         3
#define STAR_H         2
#define CASTLE_W       9
#define CASTLE_H       5
#define CLOUD_W        7
#define CLOUD_H        2
#define MOUNTAIN_W     9
#define MOUNTAIN_H     4

// Color Pair IDs
#define COLOR_MARIO      1
#define COLOR_INVINCIBLE 2
#define COLOR_PIPE       3
#define COLOR_STAR       4
#define COLOR_GROUND     5
#define COLOR_CASTLE     6
#define COLOR_GOOMBA     7
#define COLOR_FIRE       8

// ============================================================================
// ASCII Art Sprite Definitions (Anchored at Bottom-Left)
// ============================================================================

const char *CLOUD_SPRITE[CLOUD_H] = {
    "  .--. ",
    ".(____)"
};

const char *MOUNTAIN_SPRITE[MOUNTAIN_H] = {
    "    ^    ",
    "   / \\   ",
    "  / ^ \\  ",
    " /     \\ "
};

const char *MARIO_RUN_1[MARIO_H] = {
    " _ ",
    "(M)",
    "/ \\"
};

const char *MARIO_RUN_2[MARIO_H] = {
    " _ ",
    "(M)",
    " | "
};

const char *MARIO_JUMP[MARIO_H] = {
    "\\o/",
    " M ",
    "/ \\"
};

// Secret Konami Code 4-Row Super Fire Mario Sprites
const char *SUPER_MARIO_RUN[SUPER_MARIO_H] = {
    " _ ",
    "(M)",
    "/|\\",
    "/ \\"
};

const char *SUPER_MARIO_JUMP[SUPER_MARIO_H] = {
    "\\o/",
    "(M)",
    " | ",
    "/ \\"
};

const char *PIPE_SPRITE[PIPE_H] = {
    "[==]",
    " || ",
    " || "
};

const char *GOOMBA_1[GOOMBA_H] = {
    "/oo\\",
    " /\\ "
};

const char *GOOMBA_2[GOOMBA_H] = {
    "/oo\\",
    " \\/ "
};

const char *GOOMBA_SQUISHED[GOOMBA_H] = {
    "    ",
    "____"
};

const char *STAR_SPRITE[STAR_H] = {
    "/*\\",
    "\\_/"
};

const char *CASTLE_SPRITE[CASTLE_H] = {
    "   _T_   ",
    "  |o o|  ",
    " _|___|_ ",
    "|  [ ]  |",
    "|__[_]__|"
};

// ============================================================================
// Entity Data Structures
// ============================================================================

typedef struct {
    int y;
    int prev_y;        // Tracks height on previous frame for accurate stomps
    int vy;
    int is_jumping;
    int is_invincible;
    int star_timer;
    int konami_mode;   // Secret Fire Mario mode unlocked via Konami Code
    int score;
} Player;

typedef struct {
    int x;
    int active;
} Obstacle;

typedef struct {
    int x;
    int active;
    int squish_timer;  // > 0 when stomped flat before disappearing
} Goomba;

typedef struct {
    int x;
    int y;
    int active;
} Fireball;

typedef struct {
    int x;
    int y;
    int active;
} Star;

/*
 * ============================================================================
 * Function:    init_terminal
 * Author:      Brennan Metz (Bmetz365)
 * Description: Initializes ncurses window settings, input modes, and color pairs.
 * ============================================================================
 */
void init_terminal(void) {
    initscr();
    cbreak();
    noecho();
    curs_set(0);
    keypad(stdscr, TRUE);

    if (has_colors()) {
        start_color();
        init_pair(COLOR_MARIO,      COLOR_RED,     COLOR_BLACK);
        init_pair(COLOR_INVINCIBLE, COLOR_YELLOW,  COLOR_BLACK);
        init_pair(COLOR_PIPE,       COLOR_GREEN,   COLOR_BLACK);
        init_pair(COLOR_STAR,       COLOR_CYAN,    COLOR_BLACK);
        init_pair(COLOR_GROUND,     COLOR_WHITE,   COLOR_BLACK);
        init_pair(COLOR_CASTLE,     COLOR_MAGENTA, COLOR_BLACK);
        init_pair(COLOR_GOOMBA,     COLOR_YELLOW,  COLOR_BLACK);
        init_pair(COLOR_FIRE,       COLOR_RED,     COLOR_YELLOW);
    }
}

/*
 * ============================================================================
 * Function:    select_speed
 * Author:      Brennan Metz (Bmetz365)
 * Description: Displays the startup speed menu and listens for the secret
 *              Konami Code (arrow keys or WASD + B A) to unlock Fire Mario.
 * ============================================================================
 */
int select_speed(int *konami_unlocked) {
    int step = 0;
    *konami_unlocked = 0;

    nodelay(stdscr, FALSE);

    while (1) {
        erase();
        box(stdscr, 0, 0);
        mvprintw(4, 20, "======================================");
        mvprintw(5, 20, "       SUPER TERMINAL MARIO           ");
        mvprintw(6, 20, "======================================");
        mvprintw(9, 22, "Select Constant Game Speed:");
        mvprintw(11, 24, "[1] Normal  (Relaxed Pace)");
        mvprintw(12, 24, "[2] Fast    (Standard Arcade)");
        mvprintw(13, 24, "[3] Turbo   (Expert Reflexes)");
        mvprintw(16, 22, "Controls: [SPACE] or [UP] to Jump");
        mvprintw(17, 22, "          Jump on Goombas to stomp!");
        mvprintw(18, 22, "          [Q] to Quit");

        // Subtle secret progress stars in bottom-left corner
        if (step > 0) {
            attron(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
            for (int i = 0; i < step; i++) {
                mvaddch(SCREEN_HEIGHT - 2, 3 + i, '*');
            }
            attroff(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
        }

        refresh();

        int ch = getch();

        // Ignore split ANSI escape prefixes (ESC = 27, '[' = 91) in web terminals
        if (ch == 27 || ch == '[') {
            continue;
        }

        int key = (ch >= 'A' && ch <= 'Z') ? tolower(ch) : ch;

        // Match each step of: UP UP DOWN DOWN LEFT RIGHT LEFT RIGHT B A
        int matched = 0;
        if ((step == 0 || step == 1) && (key == KEY_UP || key == 'w')) matched = 1;
        else if ((step == 2 || step == 3) && (key == KEY_DOWN || key == 's')) matched = 1;
        else if ((step == 4 || step == 6) && (key == KEY_LEFT || key == 'a')) matched = 1;
        else if ((step == 5 || step == 7) && (key == KEY_RIGHT || key == 'd')) matched = 1;
        else if (step == 8 && key == 'b') matched = 1;
        else if (step == 9 && key == 'a') matched = 1;

        if (matched) {
            step++;
            if (step == 10) {
                *konami_unlocked = 1;
                erase();
                box(stdscr, 0, 0);
                attron(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
                mvprintw(9, 16, "********************************************");
                mvprintw(10, 16, "*  KONAMI CODE! FIRE MARIO MODE UNLOCKED!  *");
                mvprintw(11, 16, "*   Press [F] to shoot Fireballs!          *");
                mvprintw(12, 16, "********************************************");
                attroff(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
                refresh();
                usleep(1400000);
                nodelay(stdscr, TRUE);
                return 60000;
            }
        } else {
            step = (key == KEY_UP || key == 'w') ? 1 : 0;
        }

        if (ch == '1') { nodelay(stdscr, TRUE); return 85000; }
        if (ch == '2') { nodelay(stdscr, TRUE); return 60000; }
        if (ch == '3') { nodelay(stdscr, TRUE); return 42000; }
    }
}

/*
 * ============================================================================
 * Function:    init_entities
 * Author:      Brennan Metz (Bmetz365)
 * Description: Resets Mario (applying Konami Fire Mode if unlocked), pipes,
 *              Goomba enemies, fireballs, and Star power-up to start states.
 * ============================================================================
 */
void init_entities(Player *mario, Obstacle obstacles[], Goomba goombas[],
                   Fireball fireballs[], Star *star, int konami_unlocked) {
    mario->y = GROUND_ROW;
    mario->prev_y = GROUND_ROW;
    mario->vy = 0;
    mario->is_jumping = 0;
    mario->konami_mode = konami_unlocked;
    mario->is_invincible = konami_unlocked ? 1 : 0;
    mario->star_timer = konami_unlocked ? 9999 : 0;
    mario->score = 0;

    for (int i = 0; i < MAX_OBSTACLES; i++) {
        obstacles[i].active = 0;
        obstacles[i].x = 0;
    }

    for (int i = 0; i < MAX_GOOMBAS; i++) {
        goombas[i].active = 0;
        goombas[i].x = 0;
        goombas[i].squish_timer = 0;
    }

    for (int i = 0; i < MAX_FIREBALLS; i++) {
        fireballs[i].active = 0;
        fireballs[i].x = 0;
        fireballs[i].y = GROUND_ROW - 1;
    }

    star->active = 0;
    star->x = 0;
    star->y = GROUND_ROW - 4;
}

/*
 * ============================================================================
 * Function:    update_player_physics
 * Author:      Brennan Metz (Bmetz365)
 * Description: Stores previous height, updates Mario's vertical position with
 *              half-rate gravity for extended hang time, and ticks Star timers.
 * ============================================================================
 */
void update_player_physics(Player *mario, int distance) {
    mario->prev_y = mario->y;
    mario->y += mario->vy;

    if (mario->is_jumping) {
        if (distance % 2 == 0) {
            mario->vy += 1;
        }
    }

    if (mario->y >= GROUND_ROW) {
        mario->y = GROUND_ROW;
        mario->vy = 0;
        mario->is_jumping = 0;
    }

    if (mario->is_invincible && !mario->konami_mode) {
        mario->star_timer--;
        if (mario->star_timer <= 0) {
            mario->is_invincible = 0;
        }
    }
}

/*
 * ============================================================================
 * Function:    update_world
 * Author:      Brennan Metz (Bmetz365)
 * Description: Scrolls pipes, Goombas, fireballs, and Stars, spawns new
 *              hazards with jump-safe spacing, and advances the castle.
 * ============================================================================
 */
void update_world(Obstacle obstacles[], Goomba goombas[], Fireball fireballs[],
                  Star *star, int distance, int *castle_x) {
    // 1. Move existing pipes leftward (1 col/frame)
    for (int i = 0; i < MAX_OBSTACLES; i++) {
        if (obstacles[i].active) {
            obstacles[i].x--;
            if (obstacles[i].x + PIPE_W < 1) {
                obstacles[i].active = 0;
            }
        }
    }

    // 2. Move Goombas leftward (1 col/frame) & tick squish timer
    for (int i = 0; i < MAX_GOOMBAS; i++) {
        if (goombas[i].active) {
            goombas[i].x--;
            if (goombas[i].squish_timer > 0) {
                goombas[i].squish_timer--;
                if (goombas[i].squish_timer <= 0) {
                    goombas[i].active = 0;
                }
            } else if (goombas[i].x + GOOMBA_W < 1) {
                goombas[i].active = 0;
            }
        }
    }

    // 3. Move active Fireballs rightward (2 cols/frame)
    for (int i = 0; i < MAX_FIREBALLS; i++) {
        if (fireballs[i].active) {
            fireballs[i].x += 2;
            if (fireballs[i].x >= SCREEN_WIDTH - 1) {
                fireballs[i].active = 0;
            }
        }
    }

    // 4. Spawn new pipes and Goombas if castle is not yet approaching
    if (distance < CASTLE_SPAWN - 15) {
        int rightmost_hazard = 0;
        for (int i = 0; i < MAX_OBSTACLES; i++) {
            if (obstacles[i].active && obstacles[i].x > rightmost_hazard) {
                rightmost_hazard = obstacles[i].x;
            }
        }
        for (int i = 0; i < MAX_GOOMBAS; i++) {
            if (goombas[i].active && goombas[i].x > rightmost_hazard) {
                rightmost_hazard = goombas[i].x;
            }
        }

        if (rightmost_hazard < SCREEN_WIDTH - 26) {
            int roll = rand() % 100;
            if (roll < 9) {
                for (int i = 0; i < MAX_OBSTACLES; i++) {
                    if (!obstacles[i].active) {
                        obstacles[i].active = 1;
                        obstacles[i].x = SCREEN_WIDTH - 2;
                        break;
                    }
                }
            } else if (roll < 19) {
                for (int i = 0; i < MAX_GOOMBAS; i++) {
                    if (!goombas[i].active) {
                        goombas[i].active = 1;
                        goombas[i].x = SCREEN_WIDTH - 2;
                        goombas[i].squish_timer = 0;
                        break;
                    }
                }
            }
        }
    }

    // 5. Update Star power-up movement and random spawning
    if (star->active) {
        star->x--;
        if (star->x + STAR_W < 1) {
            star->active = 0;
        }
    } else if (distance < CASTLE_SPAWN - 20 && (rand() % 100 < 2)) {
        star->active = 1;
        star->x = SCREEN_WIDTH - 2;
        star->y = GROUND_ROW - 4;
    }

    // 6. Scroll Castle into view near end of level
    if (distance >= CASTLE_SPAWN) {
        (*castle_x)--;
    }
}

/*
 * ============================================================================
 * Function:    check_aabb
 * Author:      Brennan Metz (Bmetz365)
 * Description: Performs Axis-Aligned Bounding Box (AABB) overlap detection
 *              between two multi-character sprites anchored at bottom-left.
 * ============================================================================
 */
int check_aabb(int x1, int y1, int w1, int h1,
               int x2, int y2, int w2, int h2) {
    int top1 = y1 - h1 + 1;
    int top2 = y2 - h2 + 1;

    return (x1 < x2 + w2 &&
            x1 + w1 > x2 &&
            top1 < top2 + h2 &&
            top1 + h1 > top2);
}

/*
 * ============================================================================
 * Function:    check_collisions
 * Author:      Brennan Metz (Bmetz365)
 * Description: Evaluates sprite bounding-box overlaps between Mario, Fireballs,
 *              Stars, Pipes, Goombas, and the Castle.
 * ============================================================================
 */
void check_collisions(Player *mario, Obstacle obstacles[], Goomba goombas[],
                      Fireball fireballs[], Star *star, int castle_x,
                      int *game_over, int *win) {
    int current_mario_h = mario->konami_mode ? SUPER_MARIO_H : MARIO_H;

    // 0. Check Fireball hits on Goombas and Pipes
    for (int f = 0; f < MAX_FIREBALLS; f++) {
        if (!fireballs[f].active) continue;

        for (int g = 0; g < MAX_GOOMBAS; g++) {
            if (goombas[g].active && goombas[g].squish_timer == 0 &&
                check_aabb(fireballs[f].x, fireballs[f].y, 1, 1,
                           goombas[g].x, GROUND_ROW, GOOMBA_W, GOOMBA_H)) {
                fireballs[f].active = 0;
                goombas[g].squish_timer = 5;
                mario->score += 150;
                break;
            }
        }

        if (!fireballs[f].active) continue;

        for (int p = 0; p < MAX_OBSTACLES; p++) {
            if (obstacles[p].active &&
                check_aabb(fireballs[f].x, fireballs[f].y, 1, 1,
                           obstacles[p].x, GROUND_ROW, PIPE_W, PIPE_H)) {
                fireballs[f].active = 0;
                obstacles[p].active = 0;
                mario->score += 50;
                break;
            }
        }
    }

    // 1. Check Star pickup
    if (star->active &&
        check_aabb(MARIO_X, mario->y, MARIO_W, current_mario_h,
                   star->x, star->y, STAR_W, STAR_H)) {
        star->active = 0;
        mario->is_invincible = 1;
        if (!mario->konami_mode) {
            mario->star_timer = STAR_DURATION;
        }
        mario->score += 50;
    }

    // 2. Check Pipe collision (forgiving inner hitbox)
    for (int i = 0; i < MAX_OBSTACLES; i++) {
        if (obstacles[i].active &&
            check_aabb(MARIO_X, mario->y, MARIO_W, current_mario_h,
                       obstacles[i].x + 1, GROUND_ROW, PIPE_W - 2, PIPE_H - 1)) {
            if (mario->is_invincible) {
                obstacles[i].active = 0;
                mario->score += 25;
            } else {
                *game_over = 1;
                return;
            }
        }
    }

    // 3. Check Goomba collision
    for (int i = 0; i < MAX_GOOMBAS; i++) {
        if (!goombas[i].active || goombas[i].squish_timer > 0) {
            continue;
        }

        int was_airborne = (mario->is_jumping || mario->y < GROUND_ROW || mario->prev_y < GROUND_ROW);
        if (was_airborne &&
            check_aabb(MARIO_X, mario->y, MARIO_W, current_mario_h,
                       goombas[i].x - 1, GROUND_ROW, GOOMBA_W + 2, GOOMBA_H + 1)) {
            goombas[i].squish_timer = 6;
            mario->y = GROUND_ROW - GOOMBA_H;
            mario->vy = -3;
            mario->is_jumping = 1;
            mario->score += 100;
            continue;
        }

        if (check_aabb(MARIO_X, mario->y, MARIO_W, current_mario_h,
                       goombas[i].x, GROUND_ROW, GOOMBA_W, GOOMBA_H)) {
            if (mario->is_invincible) {
                goombas[i].squish_timer = 6;
                mario->score += 50;
            } else {
                *game_over = 1;
                return;
            }
        }
    }

    // 4. Check Castle arrival
    if (castle_x <= MARIO_X + 2) {
        *win = 1;
    }
}

/*
 * ============================================================================
 * Function:    draw_sprite
 * Author:      Brennan Metz (Bmetz365)
 * Description: Renders a multi-line ASCII sprite anchored at bottom-left (x, y),
 *              clipping cleanly at screen boundaries and treating spaces as clear.
 * ============================================================================
 */
void draw_sprite(int bottom_y, int left_x, const char *sprite[],
                 int height, int width, int color_pair) {
    attron(COLOR_PAIR(color_pair) | A_BOLD);
    for (int r = 0; r < height; r++) {
        int draw_y = bottom_y - (height - 1) + r;
        if (draw_y < 2 || draw_y > GROUND_ROW) continue;

        for (int c = 0; c < width; c++) {
            int draw_x = left_x + c;
            char ch = sprite[r][c];
            if (ch != ' ' && draw_x > 0 && draw_x < SCREEN_WIDTH - 1) {
                mvaddch(draw_y, draw_x, ch);
            }
        }
    }
    attroff(COLOR_PAIR(color_pair) | A_BOLD);
}

/*
 * ============================================================================
 * Function:    draw_bg_sprite
 * Author:      Brennan Metz (Bmetz365)
 * Description: Renders non-bold background scenery sprites (clouds/mountains)
 *              so they sit visually behind foreground gameplay entities.
 * ============================================================================
 */
void draw_bg_sprite(int bottom_y, int left_x, const char *sprite[],
                    int height, int width, int color_pair) {
    attron(COLOR_PAIR(color_pair));
    for (int r = 0; r < height; r++) {
        int draw_y = bottom_y - (height - 1) + r;
        if (draw_y < 2 || draw_y > GROUND_ROW) continue;

        for (int c = 0; c < width; c++) {
            int draw_x = left_x + c;
            char ch = sprite[r][c];
            if (ch != ' ' && draw_x > 0 && draw_x < SCREEN_WIDTH - 1) {
                mvaddch(draw_y, draw_x, ch);
            }
        }
    }
    attroff(COLOR_PAIR(color_pair));
}

/*
 * ============================================================================
 * Function:    render_frame
 * Author:      Brennan Metz (Bmetz365)
 * Description: Clears and draws the HUD (with session high score), parallax
 *              clouds and mountains, ground, pipes, Goombas, fireballs, Star,
 *              Castle, and Mario sprite.
 * ============================================================================
 */
void render_frame(const Player *mario, const Obstacle obstacles[],
                  const Goomba goombas[], const Fireball fireballs[],
                  const Star *star, int distance, int castle_x,
                  int high_score) {
    erase();
    box(stdscr, 0, 0);

    // Draw HUD
    mvprintw(1, 3, "SCORE: %04d", mario->score);
    mvprintw(1, 17, "BEST: %04d", high_score);
    mvprintw(1, 30, "DIST: %d/%d", distance, WIN_DISTANCE);

    if (mario->konami_mode) {
        attron(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
        mvprintw(1, 48, "FIRE MARIO [F:SHOOT]");
        attroff(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
    } else if (mario->is_invincible) {
        attron(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
        mvprintw(1, 50, "STAR POWER: %03d", mario->star_timer);
        attroff(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
    } else {
        mvprintw(1, 50, "STATUS: NORMAL");
    }

    // Draw Parallax Distant Mountains (scroll at 1/4 foreground speed)
    int mtn_span = SCREEN_WIDTH + MOUNTAIN_W;
    int mtn1_x = SCREEN_WIDTH - ((distance / 4) % mtn_span);
    int mtn2_x = SCREEN_WIDTH - (((distance / 4) + (mtn_span / 2)) % mtn_span);
    draw_bg_sprite(GROUND_ROW, mtn1_x, MOUNTAIN_SPRITE,
                   MOUNTAIN_H, MOUNTAIN_W, COLOR_PIPE);
    draw_bg_sprite(GROUND_ROW, mtn2_x, MOUNTAIN_SPRITE,
                   MOUNTAIN_H, MOUNTAIN_W, COLOR_STAR);

    // Draw Parallax Sky Clouds (scroll at 1/3 foreground speed)
    int cloud_span = SCREEN_WIDTH + CLOUD_W;
    int cloud1_x = SCREEN_WIDTH - ((distance / 3) % cloud_span);
    int cloud2_x = SCREEN_WIDTH - (((distance / 3) + (cloud_span / 3)) % cloud_span);
    int cloud3_x = SCREEN_WIDTH - (((distance / 3) + (2 * cloud_span / 3)) % cloud_span);
    draw_bg_sprite(5, cloud1_x, CLOUD_SPRITE, CLOUD_H, CLOUD_W, COLOR_GROUND);
    draw_bg_sprite(7, cloud2_x, CLOUD_SPRITE, CLOUD_H, CLOUD_W, COLOR_GROUND);
    draw_bg_sprite(4, cloud3_x, CLOUD_SPRITE, CLOUD_H, CLOUD_W, COLOR_GROUND);

    // Draw Ground
    attron(COLOR_PAIR(COLOR_GROUND));
    for (int c = 1; c < SCREEN_WIDTH - 1; c++) {
        mvaddch(GROUND_ROW + 1, c, '=');
        mvaddch(GROUND_ROW + 2, c, ':');
    }
    attroff(COLOR_PAIR(COLOR_GROUND));

    // Draw Pipe Sprites
    for (int i = 0; i < MAX_OBSTACLES; i++) {
        if (obstacles[i].active) {
            draw_sprite(GROUND_ROW, obstacles[i].x, PIPE_SPRITE,
                        PIPE_H, PIPE_W, COLOR_PIPE);
        }
    }

    // Draw Goomba Sprites
    const char **walk_goomba = ((distance / 2) % 2 == 0) ? GOOMBA_1 : GOOMBA_2;
    for (int i = 0; i < MAX_GOOMBAS; i++) {
        if (goombas[i].active) {
            const char **sprite = (goombas[i].squish_timer > 0)
                                  ? GOOMBA_SQUISHED : walk_goomba;
            draw_sprite(GROUND_ROW, goombas[i].x, sprite,
                        GOOMBA_H, GOOMBA_W, COLOR_GOOMBA);
        }
    }

    // Draw Active Fireballs
    attron(COLOR_PAIR(COLOR_FIRE) | A_BOLD);
    for (int i = 0; i < MAX_FIREBALLS; i++) {
        if (fireballs[i].active && fireballs[i].x < SCREEN_WIDTH - 1) {
            mvaddch(fireballs[i].y, fireballs[i].x, '*');
        }
    }
    attroff(COLOR_PAIR(COLOR_FIRE) | A_BOLD);

    // Draw Star Power-Up Sprite
    if (star->active) {
        draw_sprite(star->y, star->x, STAR_SPRITE,
                    STAR_H, STAR_W, COLOR_STAR);
    }

    // Draw Castle Sprite when scrolling into view
    if (castle_x < SCREEN_WIDTH - 1) {
        draw_sprite(GROUND_ROW, castle_x, CASTLE_SPRITE,
                    CASTLE_H, CASTLE_W, COLOR_CASTLE);
    }

    // Draw Mario (Standard 3-row or Konami 4-row Super Fire Mario)
    if (mario->konami_mode) {
        const char **super_sprite = mario->is_jumping ? SUPER_MARIO_JUMP : SUPER_MARIO_RUN;
        int flash_color = (distance % 2 == 0) ? COLOR_INVINCIBLE : COLOR_MARIO;
        draw_sprite(mario->y, MARIO_X, super_sprite,
                    SUPER_MARIO_H, MARIO_W, flash_color);
    } else {
        const char **current_mario;
        if (mario->is_jumping) {
            current_mario = MARIO_JUMP;
        } else {
            current_mario = ((distance / 3) % 2 == 0) ? MARIO_RUN_1 : MARIO_RUN_2;
        }
        int mario_color = mario->is_invincible ? COLOR_INVINCIBLE : COLOR_MARIO;
        draw_sprite(mario->y, MARIO_X, current_mario,
                    MARIO_H, MARIO_W, mario_color);
    }

    refresh();
}

/*
 * ============================================================================
 * Function:    show_end_screen
 * Author:      Brennan Metz (Bmetz365)
 * Description: Displays the final Victory or Game Over banner, session high
 *              score, and prompts to press [R] to replay or [Q] to quit.
 * ============================================================================
 */
int show_end_screen(int win, int score, int high_score) {
    erase();
    box(stdscr, 0, 0);

    if (win) {
        attron(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
        mvprintw(7, 20, "************************************");
        mvprintw(8, 20, "*   VICTORY! YOU REACHED CASTLE!   *");
        mvprintw(9, 20, "************************************");
        attroff(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
    } else {
        attron(COLOR_PAIR(COLOR_MARIO) | A_BOLD);
        mvprintw(7, 24, "============================");
        mvprintw(8, 24, "         GAME OVER          ");
        mvprintw(9, 24, "============================");
        attroff(COLOR_PAIR(COLOR_MARIO) | A_BOLD);
    }

    mvprintw(12, 28, "Final Score: %04d", score);
    mvprintw(13, 28, "High Score:  %04d", high_score);

    if (score > 0 && score == high_score) {
        attron(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
        mvprintw(15, 30, "NEW HIGH SCORE!");
        attroff(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
    }

    mvprintw(18, 19, "Press [R] to Play Again or [Q] to Quit");
    refresh();

    nodelay(stdscr, FALSE);
    while (1) {
        int ch = getch();
        if (ch == 'r' || ch == 'R') {
            nodelay(stdscr, TRUE);
            return 1;
        }
        if (ch == 'q' || ch == 'Q') {
            return 0;
        }
    }
}

/*
 * ============================================================================
 * Function:    main
 * Author:      Brennan Metz (Bmetz365)
 * Description: Entry point orchestrating game initialization, replay loop,
 *              session high score, Konami Code unlocks, and rendering.
 * ============================================================================
 */
int main(void) {
    srand((unsigned int)time(NULL));
    init_terminal();

    int high_score = 0;
    int play_again = 1;

    while (play_again) {
        int konami_unlocked = 0;
        int frame_delay = select_speed(&konami_unlocked);

        Player mario;
        Obstacle obstacles[MAX_OBSTACLES];
        Goomba goombas[MAX_GOOMBAS];
        Fireball fireballs[MAX_FIREBALLS];
        Star star;
        init_entities(&mario, obstacles, goombas, fireballs, &star, konami_unlocked);

        int distance = 0;
        int castle_x = SCREEN_WIDTH - 2;
        int game_over = 0;
        int win = 0;
        int jump_buffer = 0;
        int quit_early = 0;

        while (!game_over && !win) {
            int ch = getch();
            if (ch == ' ' || ch == KEY_UP || ch == 'w' || ch == 'W') {
                jump_buffer = 3;
            } else if ((ch == 'f' || ch == 'F') && mario.konami_mode) {
                // Launch Fireball in Konami Fire Mario mode
                for (int i = 0; i < MAX_FIREBALLS; i++) {
                    if (!fireballs[i].active) {
                        fireballs[i].active = 1;
                        fireballs[i].x = MARIO_X + MARIO_W;
                        fireballs[i].y = mario.y - 1;
                        break;
                    }
                }
            } else if (ch == 'q' || ch == 'Q') {
                quit_early = 1;
                break;
            }

            if (jump_buffer > 0) {
                if (!mario.is_jumping) {
                    mario.vy = -3;
                    mario.is_jumping = 1;
                    jump_buffer = 0;
                } else {
                    jump_buffer--;
                }
            }

            update_player_physics(&mario, distance);
            update_world(obstacles, goombas, fireballs, &star, distance, &castle_x);
            check_collisions(&mario, obstacles, goombas, fireballs, &star,
                             castle_x, &game_over, &win);

            distance++;
            mario.score++;
            if (mario.score > high_score) {
                high_score = mario.score;
            }

            render_frame(&mario, obstacles, goombas, fireballs, &star,
                         distance, castle_x, high_score);
            usleep((useconds_t)frame_delay);
        }

        if (quit_early) {
            break;
        }

        play_again = show_end_screen(win, mario.score, high_score);
    }

    endwin();
    return 0;
}
