/*
 * ============================================================================
 * Project:     Terminal Mario with ASCII Sprites & Goombas (ncurses)
 * Author:      Brennan Metz (Bmetz365)
 * Description: Side-scrolling terminal platformer featuring multi-line ASCII
 *              sprites, jumping animations with input buffering, patrol Goomba
 *              enemies with stomp and squish mechanics, AABB bounding-box
 *              collision, Star invincibility power-ups, speed selection, and
 *              a castle goal.
 * ============================================================================
 */

#define _DEFAULT_SOURCE

#include <ncurses.h>
#include <unistd.h>
#include <stdlib.h>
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
#define STAR_DURATION  120  // Frames of invincibility

// Sprite Dimensions
#define MARIO_W        3
#define MARIO_H        3
#define PIPE_W         4
#define PIPE_H         3
#define GOOMBA_W       4
#define GOOMBA_H       2
#define STAR_W         3
#define STAR_H         2
#define CASTLE_W       9
#define CASTLE_H       5

// Color Pair IDs
#define COLOR_MARIO      1
#define COLOR_INVINCIBLE 2
#define COLOR_PIPE       3
#define COLOR_STAR       4
#define COLOR_GROUND     5
#define COLOR_CASTLE     6
#define COLOR_GOOMBA     7

// ============================================================================
// ASCII Art Sprite Definitions (Anchored at Bottom-Left)
// ============================================================================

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
    }
}

/*
 * ============================================================================
 * Function:    select_speed
 * Author:      Brennan Metz (Bmetz365)
 * Description: Displays a startup menu allowing the player to choose the
 *              constant speed (frame delay in microseconds) of the game.
 * ============================================================================
 */
int select_speed(void) {
    int choice = 0;
    nodelay(stdscr, FALSE);

    while (choice < '1' || choice > '3') {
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
        refresh();
        choice = getch();
    }

    nodelay(stdscr, TRUE);

    if (choice == '1') return 85000;  // 85ms per frame
    if (choice == '2') return 60000;  // 60ms per frame
    return 42000;                      // 42ms per frame
}

/*
 * ============================================================================
 * Function:    init_entities
 * Author:      Brennan Metz (Bmetz365)
 * Description: Resets Mario, pipe obstacles, Goomba enemies, and Star
 *              power-up to default starting states.
 * ============================================================================
 */
void init_entities(Player *mario, Obstacle obstacles[], Goomba goombas[], Star *star) {
    mario->y = GROUND_ROW;
    mario->prev_y = GROUND_ROW;
    mario->vy = 0;
    mario->is_jumping = 0;
    mario->is_invincible = 0;
    mario->star_timer = 0;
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
    mario->prev_y = mario->y;  // Save height before updating position
    mario->y += mario->vy;

    if (mario->is_jumping) {
        // Apply gravity every 2nd frame for floatier, easier-to-time pipe jumps
        if (distance % 2 == 0) {
            mario->vy += 1;
        }
    }

    if (mario->y >= GROUND_ROW) {
        mario->y = GROUND_ROW;
        mario->vy = 0;
        mario->is_jumping = 0;
    }

    if (mario->is_invincible) {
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
 * Description: Scrolls pipes, Goombas, and Stars leftward, spawns new hazards
 *              with jump-safe spacing, and advances the castle.
 * ============================================================================
 */
void update_world(Obstacle obstacles[], Goomba goombas[], Star *star,
                  int distance, int *castle_x) {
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

    // 3. Spawn new pipes and Goombas if castle is not yet approaching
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

        // Maintain safe spacing between pipes and Goombas
        if (rightmost_hazard < SCREEN_WIDTH - 26) {
            int roll = rand() % 100;
            if (roll < 9) {
                // Spawn Pipe
                for (int i = 0; i < MAX_OBSTACLES; i++) {
                    if (!obstacles[i].active) {
                        obstacles[i].active = 1;
                        obstacles[i].x = SCREEN_WIDTH - 2;
                        break;
                    }
                }
            } else if (roll < 19) {
                // Spawn Goomba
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

    // 4. Update Star power-up movement and random spawning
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

    // 5. Scroll Castle into view near end of level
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
 * Description: Evaluates sprite bounding-box overlaps between Mario, Stars,
 *              forgiving Pipe hitboxes, Goombas, and the Castle.
 * ============================================================================
 */
void check_collisions(Player *mario, Obstacle obstacles[], Goomba goombas[],
                      Star *star, int castle_x, int *game_over, int *win) {
    // 1. Check Star pickup
    if (star->active &&
        check_aabb(MARIO_X, mario->y, MARIO_W, MARIO_H,
                   star->x, star->y, STAR_W, STAR_H)) {
        star->active = 0;
        mario->is_invincible = 1;
        mario->star_timer = STAR_DURATION;
        mario->score += 50;
    }

    // 2. Check Pipe collision (forgiving inner hitbox avoids unfair edge clips)
    for (int i = 0; i < MAX_OBSTACLES; i++) {
        if (obstacles[i].active &&
            check_aabb(MARIO_X, mario->y, MARIO_W, MARIO_H,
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

        // First check generous stomp box if Mario was in the air on this or previous tick
        int was_airborne = (mario->is_jumping || mario->y < GROUND_ROW || mario->prev_y < GROUND_ROW);
        if (was_airborne &&
            check_aabb(MARIO_X, mario->y, MARIO_W, MARIO_H,
                       goombas[i].x - 1, GROUND_ROW, GOOMBA_W + 2, GOOMBA_H + 1)) {
            goombas[i].squish_timer = 6;
            mario->y = GROUND_ROW - GOOMBA_H;
            mario->vy = -3;
            mario->is_jumping = 1;
            mario->score += 100;
            continue;
        }

        // Otherwise check direct ground-level body hit
        if (check_aabb(MARIO_X, mario->y, MARIO_W, MARIO_H,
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
 * Function:    render_frame
 * Author:      Brennan Metz (Bmetz365)
 * Description: Clears and draws the HUD, ground, pipe sprites, animated/squished
 *              Goomba sprites, Star sprite, Castle sprite, and Mario sprite.
 * ============================================================================
 */
void render_frame(const Player *mario, const Obstacle obstacles[],
                  const Goomba goombas[], const Star *star,
                  int distance, int castle_x) {
    erase();
    box(stdscr, 0, 0);

    // Draw HUD
    mvprintw(1, 3, "SCORE: %04d", mario->score);
    mvprintw(1, 24, "DISTANCE: %d / %d", distance, WIN_DISTANCE);

    if (mario->is_invincible) {
        attron(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
        mvprintw(1, 50, "STAR POWER: %d", mario->star_timer);
        attroff(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
    } else {
        mvprintw(1, 50, "STATUS: NORMAL");
    }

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

    // Draw Goomba Sprites (Walking cycle or squished frame)
    const char **walk_goomba = ((distance / 2) % 2 == 0) ? GOOMBA_1 : GOOMBA_2;
    for (int i = 0; i < MAX_GOOMBAS; i++) {
        if (goombas[i].active) {
            const char **sprite = (goombas[i].squish_timer > 0)
                                  ? GOOMBA_SQUISHED : walk_goomba;
            draw_sprite(GROUND_ROW, goombas[i].x, sprite,
                        GOOMBA_H, GOOMBA_W, COLOR_GOOMBA);
        }
    }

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

    // Select Mario Sprite Frame (Jump vs. 2-Frame Run Cycle)
    const char **current_mario;
    if (mario->is_jumping) {
        current_mario = MARIO_JUMP;
    } else {
        current_mario = ((distance / 3) % 2 == 0) ? MARIO_RUN_1 : MARIO_RUN_2;
    }

    int mario_color = mario->is_invincible ? COLOR_INVINCIBLE : COLOR_MARIO;
    draw_sprite(mario->y, MARIO_X, current_mario,
                MARIO_H, MARIO_W, mario_color);

    refresh();
}

/*
 * ============================================================================
 * Function:    show_end_screen
 * Author:      Brennan Metz (Bmetz365)
 * Description: Displays the final Victory or Game Over banner and waits for
 *              key confirmation before exiting ncurses.
 * ============================================================================
 */
void show_end_screen(int win, int score) {
    erase();
    box(stdscr, 0, 0);

    if (win) {
        attron(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
        mvprintw(9, 20, "************************************");
        mvprintw(10, 20, "*   VICTORY! YOU REACHED CASTLE!   *");
        mvprintw(11, 20, "************************************");
        attroff(COLOR_PAIR(COLOR_INVINCIBLE) | A_BOLD);
    } else {
        attron(COLOR_PAIR(COLOR_MARIO) | A_BOLD);
        mvprintw(9, 24, "============================");
        mvprintw(10, 24, "         GAME OVER          ");
        mvprintw(11, 24, "============================");
        attroff(COLOR_PAIR(COLOR_MARIO) | A_BOLD);
    }

    mvprintw(14, 30, "Final Score: %d", score);
    mvprintw(17, 24, "Press any key to exit...");
    refresh();

    nodelay(stdscr, FALSE);
    getch();
}

/*
 * ============================================================================
 * Function:    main
 * Author:      Brennan Metz (Bmetz365)
 * Description: Entry point orchestrating game initialization, buffered jump
 *              polling, physics updates, collision resolution, and rendering.
 * ============================================================================
 */
int main(void) {
    srand((unsigned int)time(NULL));
    init_terminal();

    int frame_delay = select_speed();

    Player mario;
    Obstacle obstacles[MAX_OBSTACLES];
    Goomba goombas[MAX_GOOMBAS];
    Star star;
    init_entities(&mario, obstacles, goombas, &star);

    int distance = 0;
    int castle_x = SCREEN_WIDTH - 2;
    int game_over = 0;
    int win = 0;
    int jump_buffer = 0;

    while (!game_over && !win) {
        int ch = getch();
        if (ch == ' ' || ch == KEY_UP || ch == 'w' || ch == 'W') {
            jump_buffer = 3;  // Buffer jump press for 3 frames
        } else if (ch == 'q' || ch == 'Q') {
            break;
        }

        if (jump_buffer > 0) {
            if (!mario.is_jumping) {
                mario.vy = -3;  // Paired with half-rate gravity for long hang time
                mario.is_jumping = 1;
                jump_buffer = 0;
            } else {
                jump_buffer--;
            }
        }

        update_player_physics(&mario, distance);
        update_world(obstacles, goombas, &star, distance, &castle_x);
        check_collisions(&mario, obstacles, goombas, &star, castle_x, &game_over, &win);

        distance++;
        mario.score++;

        render_frame(&mario, obstacles, goombas, &star, distance, castle_x);
        usleep((useconds_t)frame_delay);
    }

    if (game_over || win) {
        show_end_screen(win, mario.score);
    }

    endwin();
    return 0;
}
