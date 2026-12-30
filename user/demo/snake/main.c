// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

//
// Based on the snake sample code from the geeksforgeeks.org website
//

#include <ctype.h>
#include <dispatch.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <flowterm.h>
#include <time.h>
#include <ext/math.h>
#include <ext/stdlib.h>
#include <ext/string.h>
#include <ext/nanotime.h>
#include <serena/proc_event.h>
#include <serena/process.h>


#define INFO_HEIGHT 5

// The game is won once the snake has reached this length
#define MAXSNAKELENGTH          100

#define MAX_PLAYFIELD_WIDTH     40
#define MAX_PLAYFIELD_HEIGHT    22
#define MIN_PLAYFIELD_WIDTH     4
#define MIN_PLAYFIELD_HEIGHT    4

// Column of the score value in the info area (after "Score: ")
#define SCORE_X                 8

#define DRAW_FULL_FRAME         1
#define DRAW_SNAKE_MOVE         2
#define DRAW_SNAKE_GROWTH       4
#define DRAW_FRUIT_PLACEMENT    8
#define DRAW_SCORE_CHANGE       16
#define DRAW_PAUSE_CHANGE       32


enum {
    GAME_RUNNING = 0,
    GAME_QUIT,          // user quit the game
    GAME_WON,
    GAME_LOST
};


static ft_event_t event;
static nanotime_t game_loop_delay;

static int playfield_x, playfield_y;
static int playfield_width, playfield_height;

static int snake_len;
static int snake_x[MAXSNAKELENGTH], snake_y[MAXSNAKELENGTH];
static int snake_old_tail_x, snake_old_tail_y;

static int fruit_x, fruit_y;

static int dx, dy;
static int prev_dx, prev_dy;
static int score;
static int game_state;
static bool game_paused;
static bool is_suspended;       // Ctrl-Z was pressed. The screen belongs to someone else until we receive PROC_EVT_RESUME
static int draw_flags;


// Places the fruit on a random cell that is not occupied by the snake. Returns
// false if there is no free cell left.
static bool place_fruit(void)
{
    static bool occupied[MAX_PLAYFIELD_WIDTH * MAX_PLAYFIELD_HEIGHT];
    const int free_cells = playfield_width * playfield_height - snake_len;

    if (free_cells <= 0) {
        return false;
    }

    memset(occupied, 0, sizeof(occupied));
    for (int i = 0; i < snake_len; i++) {
        occupied[snake_y[i] * playfield_width + snake_x[i]] = true;
    }


    // Pick the n-th free cell. This always terminates, no matter how much of
    // the playfield the snake covers.
    int n = rand() % free_cells;

    for (int i = 0; i < playfield_width * playfield_height; i++) {
        if (!occupied[i]) {
            if (n == 0) {
                fruit_x = i % playfield_width;
                fruit_y = i / playfield_width;
                draw_flags |= DRAW_FRUIT_PLACEMENT;
                return true;
            }
            n--;
        }
    }

    return false;
}

static void setup(void)
{
    if (ft_init(0) != 0) {
        fputs("snake: unable to initialize the terminal\n", stderr);
        exit(EXIT_FAILURE);
    }

    int screen_width, screen_height;
    ft_screensize(&screen_width, &screen_height);

    // -2 for the playfield border
    playfield_width = __min(MAX_PLAYFIELD_WIDTH, screen_width - 2);
    playfield_height = __min(screen_height, MAX_PLAYFIELD_HEIGHT + 2 + INFO_HEIGHT) - 2 - INFO_HEIGHT;

    if (playfield_width < MIN_PLAYFIELD_WIDTH || playfield_height < MIN_PLAYFIELD_HEIGHT) {
        ft_cleanup();
        fputs("snake: the terminal window is too small\n", stderr);
        exit(EXIT_FAILURE);
    }

    ft_cursor(FT_OFF);
    ft_mousecntl(FT_ENABLED);
    ft_flush();
    setvbuf(stdout, NULL, _IOFBF, screen_width * screen_height);

    game_state = GAME_RUNNING;
    game_paused = false;
    dx = 0;
    dy = 0;
    prev_dx = 0;
    prev_dy = 0;
    score = 0;

    nanotime_from_ms(&game_loop_delay, 140);

    playfield_x = (screen_width - (playfield_width + 2)) / 2;
    playfield_y = 0;

    snake_len = 1;
    snake_x[0] = playfield_width / 2;
    snake_y[0] = playfield_height / 2;

    srand(time(NULL));
    
    (void) place_fruit();

    draw_flags |= DRAW_FULL_FRAME;
}

static void cleanup(void)
{
    ft_cleanup();
}


static void handle_key(const ft_event_t* _Nonnull evt)
{
    switch (evt->data.character.unicode) {
    case 3:     // Ctrl-C
    case 17:    // Ctrl-Q
    case FT_CHAR_ESCAPE:
        game_state = GAME_QUIT;
        break;

    case ' ':
        game_paused = !game_paused;
        draw_flags |= DRAW_PAUSE_CHANGE;
        break;
    }

    if (game_paused || game_state != GAME_RUNNING) {
        return;
    }


    switch (evt->data.character.unicode) {
    case 'a':
    case 'A':
    case FT_CHAR_CURSOR_LEFT:
        if (prev_dx != 1) {
            dx = -1;
            dy =  0;
        }
        break;

    case 'd':
    case 'D':
    case FT_CHAR_CURSOR_RIGHT:
        if (prev_dx != -1) {
            dx = 1;
            dy = 0;
        }
        break;

    case 'w':
    case 'W':
    case FT_CHAR_CURSOR_UP:
        if (prev_dy != 1) {
            dx =  0;
            dy = -1;
        }
        break;

    case 's':
    case 'S':
    case FT_CHAR_CURSOR_DOWN:
        if (prev_dy != -1) {
            dx = 0;
            dy = 1;
        }
        break;
    }
}

// Steers the snake towards the mouse location along the axis with the larger
// distance
static void handle_mouse(const ft_event_t* _Nonnull evt)
{
    if (game_paused || game_state != GAME_RUNNING) {
        return;
    }


    // Mouse coordinates are 1-based screen coordinates. Convert them to 0-based
    // playfield coordinates (+2: see draw_delta_frame())
    const int vec_x = (evt->data.mouse.x - (playfield_x + 2)) - snake_x[0];
    const int vec_y = (evt->data.mouse.y - (playfield_y + 2)) - snake_y[0];
    int new_dx, new_dy;

    if (vec_x == 0 && vec_y == 0) {
        return;
    }

    if (__abs(vec_x) >= __abs(vec_y)) {
        // X axis
        new_dx = (vec_x < 0) ? -1 : 1;
        new_dy = 0;
    }
    else {
        // Y axis
        new_dx = 0;
        new_dy = (vec_y < 0) ? -1 : 1;
    }


    // The snake can not reverse its direction (same rule as for the keys)
    if (new_dx == -prev_dx && new_dy == -prev_dy) {
        return;
    }

    dx = new_dx;
    dy = new_dy;
}

static void input(void)
{
    prev_dx = dx;
    prev_dy = dy;

    // Process all pending events so that the snake reacts to the most recent
    // input. prev_dx/prev_dy hold the direction of the last move and thus the
    // snake can not reverse into itself even if multiple keys are pressed
    // between two moves.
    while (game_state == GAME_RUNNING && ft_getevent(FT_ANY, FT_NONBLOCKING, &event) == 0) {
        switch (event.type) {
            case FT_EVT_EOF:
                game_state = GAME_QUIT;
                break;

            case FT_EVT_CHAR:
                handle_key(&event);
                break;

            case FT_EVT_MOUSE_DOWN:
            case FT_EVT_MOUSE_DRAG:
                handle_mouse(&event);
                break;

            default:
                // ignore
                break;
        }
    }
}

// Returns the text that is shown to the right of the score
static const char* _Nonnull pause_text(void)
{
    return (game_paused) ? "(paused)" : "        ";
}

static void draw_full_frame(void)
{
    // Someone else may have changed this while we were in the background
    ft_cursor(FT_OFF);
    ft_mousecntl(FT_ENABLED);

    ft_cls();

    // Playfield
    ft_fgcolor(&ft_ansi_green);
    ft_moveto(playfield_x + 1, playfield_y + 1);
    ft_drawrect(&ft_rectstyle_hflat, playfield_width + 2, playfield_height + 2);

    // Info (limit height to INFO_HEIGHT)
    ft_iprintf("\n\nScore: %d  %s\n\n", score, pause_text());
    ft_puts("Press W, A, S, D to move the snake.\n");
    ft_puts("Press SPACE to pause/resume the game and ESC to quit.");

    // Fruit
    ft_fgcolor(&ft_ansi_red);
    ft_moveto(fruit_x + playfield_x + 2, fruit_y + playfield_y + 2);
    ft_putc('*');

    // Snake
    ft_fgcolor(&ft_ansi_yellow);
    ft_moveto(snake_x[0] + playfield_x + 2, snake_y[0] + playfield_y + 2);
    ft_putc('O');
    for (int i = 1; i < snake_len; i++) {
        ft_moveto(snake_x[i] + playfield_x + 2, snake_y[i] + playfield_y + 2);
        ft_putc('o');
    }
}

static void draw_delta_frame(int flags)
{
    // +2 in here for (1) adjusting to 1-based coords and (2) skipping over the
    // left/top playfield border

    if ((flags & DRAW_FRUIT_PLACEMENT) != 0) {
        ft_fgcolor(&ft_ansi_red);
        ft_moveto(fruit_x + playfield_x + 2, fruit_y + playfield_y + 2);
        ft_putc('*');
    }


    if ((flags & DRAW_SNAKE_MOVE) != 0) {
        ft_fgcolor(&ft_ansi_yellow);
        ft_moveto(snake_x[0] + playfield_x + 2, snake_y[0] + playfield_y + 2);
        ft_putc('O');

        if (snake_len > 1) {
            ft_moveto(snake_x[1] + playfield_x + 2, snake_y[1] + playfield_y + 2);
            ft_putc('o');
        }

        // Note: we keep the last snake segment on the screen if the snake has
        // grown in length. This old segment is the new snake segment for this
        // frame. 
        if ((flags & DRAW_SNAKE_GROWTH) == 0) {
            ft_moveto(snake_old_tail_x + playfield_x + 2, snake_old_tail_y + playfield_y + 2);
            ft_putc(' ');
        }
    }


    if ((flags & (DRAW_SCORE_CHANGE|DRAW_PAUSE_CHANGE)) != 0) {
        // The score never decreases and thus the new score text always fully
        // covers the old one
        ft_fgcolor(&ft_ansi_green);
        ft_moveto(SCORE_X, playfield_height + 4);
        ft_iprintf("%d  %s", score, pause_text());
    }
}

static void draw(void)
{
    // A lost game is not drawn because the snake head may be outside the
    // playfield
    if (game_state == GAME_LOST || game_state == GAME_QUIT) {
        return;
    }

    if ((draw_flags & DRAW_FULL_FRAME) != 0) {
        draw_full_frame();
    }
    else if (draw_flags != 0) {
        draw_delta_frame(draw_flags);
    }

    draw_flags = 0;
    ft_flush();
}

// Moves the cursor below the info area so that the shell prompt doesn't overwrite the
// playfield
static void move_below_info(void)
{
    ft_moveto(1, playfield_y + playfield_height + 2 + INFO_HEIGHT);
    ft_putc('\n');
}

// Prints 'msg' framed by a line of spaces above and below in the center of the
// playfield. This keeps the message readable while most of the playfield stays
// visible.
static void draw_game_over_message(const char* _Nonnull msg)
{
    const int w = (int)strlen(msg) + 2;
    const int x = __max(1, playfield_x + 2 + (playfield_width - w) / 2);
    const int y = __max(1, playfield_y + 2 + (playfield_height - 3) / 2);

    ft_fgcolor(&ft_ansi_white);
    ft_moveto(x, y);
    ft_iprintf("%*s", w, "");
    ft_moveto(x, y + 1);
    ft_iprintf(" %s ", msg);
    ft_moveto(x, y + 2);
    ft_iprintf("%*s", w, "");

    move_below_info();
    ft_flush();
}

static void logic(void)
{
    if (game_paused || game_state != GAME_RUNNING || (dx == 0 && dy == 0)) {
        return;
    }


    // Save the old tail of the snake so that the draw_changes() function can
    // erase the tail from the screen
    snake_old_tail_x = snake_x[snake_len - 1];
    snake_old_tail_y = snake_y[snake_len - 1];


    // Make the snake body follow the snake head
    for (int i = snake_len - 1; i >= 1; i--) {
        snake_x[i] = snake_x[i - 1];
        snake_y[i] = snake_y[i - 1];
    }
    

    // Update the snake head location based on user input
    snake_x[0] += dx;
    snake_y[0] += dy;

    draw_flags |= DRAW_SNAKE_MOVE;


    // Snake head hits a wall -> game over
    if (snake_x[0] < 0 || snake_x[0] >= playfield_width || snake_y[0] < 0 || snake_y[0] >= playfield_height) {
        game_state = GAME_LOST;
        return;
    }
    

    // Snake head hits snake body -> game over
    const int hx = snake_x[0];
    const int hy = snake_y[0];

    for (int i = 1; i < snake_len; i++) {
        if (hx == snake_x[i] && hy == snake_y[i]) {
            game_state = GAME_LOST;
            return;
        }
    }


    // Snake head hits fruit -> increase score and grow snake
    if (hx == fruit_x && hy == fruit_y) {
        score += 10;

        // The new tail segment occupies the cell that the old tail just left.
        // The DRAW_SNAKE_GROWTH flag tells draw_delta_frame() to not erase it.
        snake_x[snake_len] = snake_old_tail_x;
        snake_y[snake_len] = snake_old_tail_y;
        snake_len++;

        draw_flags |= DRAW_SNAKE_GROWTH | DRAW_SCORE_CHANGE;


        // Place the fruit after growing the snake so that it can not end up
        // under the new tail segment
        if (snake_len >= MAXSNAKELENGTH || !place_fruit()) {
            game_state = GAME_WON;
        }
    }
}

// Removes the game from the screen and exits
static _Noreturn void quit(void)
{
    ft_cls();
    cleanup();
    exit(EXIT_SUCCESS);
}

static void game_loop(void* ctx)
{
    if (is_suspended) {
        // We have just been resumed and on_resume() is about to run
        return;
    }

    input();
    logic();
    draw();
    
    if (game_state != GAME_RUNNING) {
        switch (game_state) {
            case GAME_WON:
                draw_game_over_message("Game Won!");
                break;

            case GAME_LOST:
                draw_game_over_message("Game Lost!");
                break;

            default:
                quit();
                /* NOT REACHED */
        }

        cleanup();
        exit(EXIT_SUCCESS);
    }
}


// The process event handlers run on the main queue and thus never at the same time as
// game_loop()

// Ctrl-C
static void on_interrupt(void* ctx)
{
    quit();
}

// We are running again. This may still be in the background, where the terminal suspends us as
// soon as game_loop() tries to read the input. So don't draw anything here. The player continues
// the game with the space key
static void on_resume(void* ctx)
{
    is_suspended = false;
    game_paused = true;
    draw_flags |= DRAW_FULL_FRAME;
}

// Ctrl-Z. The game is about to go to the background. Leave the terminal in a clean state
// and then do what the system would have done
static void on_suspend(void* ctx)
{
    is_suspended = true;
    move_below_info();
    ft_reset();

    if (proc_suspend(PROC_SELF) != 0) {
        on_resume(NULL);
    }
}

// Ctrl-C and Ctrl-Z simply terminate or suspend the game without cleaning up the screen if
// this fails
static void setup_events(void)
{
    dispatch_t main_queue = dispatch_main_queue();

    (void) dispatch_on_proc(main_queue, PROC_EVT_INTERRUPT, on_interrupt, NULL);
    (void) dispatch_on_proc(main_queue, PROC_EVT_RESUME, on_resume, NULL);
    (void) dispatch_on_proc(main_queue, PROC_EVT_SUSPEND, on_suspend, NULL);
}


int main(int argc, char *argv[])
{
    setup_events();
    setup();

    if (dispatch_repeating(dispatch_main_queue(), 0, &NANOTIME_ZERO, &game_loop_delay, game_loop, NULL) != 0) {
        cleanup();
        perror("snake");
        exit(EXIT_FAILURE);
    }

    dispatch_run_main_queue();
    /* NOT REACHED */
    return 0;
}
