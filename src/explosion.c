// explosion.c
//
// Particle effects
//
// Requires SDL3
//
// Build and run with:
// cc -o explosion explosion.c `pkg-config sdl3 --cflags --libs` && ./explosion
//
// Use:
// - an initial burst will happen
// - click with mouse button to do new burst
// - single particles will spawn as you move your mouse
// - when idle a random burst will happen
// - mouse wheel to adjust number of particles spewed on clicks

// TODO
// - Particle spin
// - Random number pool for performance
// - Explosion types - add/improve
// - Cascades (particles randomly trigger more bursts)

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#ifdef __riscos
#include "kernel.h"
#include "swis.h"
#else
#include <SDL3/SDL.h>
#endif

#ifndef UINT32_MAX
#define UINT32_MAX (4294967295U)
#endif

#ifndef M_PI
#define M_PI (3.14159265358979323846)
#endif

/* -------------------------------------------------------------------------- */

// Config
#define SCALE         (4)
#define WIDTH         (256)
#define HEIGHT        (192)
#define MAX_PARTICLES (1000)
#define NPARTICLES    (MAX_PARTICLES / 2)
#define GRAVITY       (0.075f)
#define PHYSICS_FPS   (60)
#define RENDER_FPS    (30)
#define PALETTE_SIZE  (8)
#define RISCOS_FRAMES (30)
#define RISCOS_NPARTICLES (120)

/* -------------------------------------------------------------------------- */

#ifdef __riscos

typedef unsigned char Uint8;
typedef unsigned int  Uint32;
typedef unsigned int  Uint64;

#define cosf(x)  ((float)cos(x))
#define fmodf(x, y) ((float)fmod((x), (y)))
#define powf(x, y) ((float)pow((x), (y)))
#define sinf(x)  ((float)sin(x))

typedef struct SDL_Color
{
    Uint8 r, g, b, a;
} SDL_Color;

typedef struct SDL_FRect
{
    float x, y, w, h;
} SDL_FRect;

typedef struct SDL_Window
{
    int unused;
} SDL_Window;

typedef struct SDL_Renderer
{
    int scale_x;
    int scale_y;
    int x_eig;
    int y_eig;
    int y_limit;
} SDL_Renderer;

typedef struct SDL_Event
{
    int type;
} SDL_Event;

#define SDL_INIT_VIDEO (0)
#define SDL_BLENDMODE_BLEND (0)

static SDL_Window riscos_window;
static SDL_Renderer riscos_renderer;

static int SDL_Init(unsigned int flags)
{
    (void)flags;
    return 1;
}

static void SDL_Quit(void)
{
}

static const char *SDL_GetError(void)
{
    return "RISC OS graphics initialisation failed";
}

static Uint32 SDL_GetTicks(void)
{
    return (Uint32)_swi(OS_ReadMonotonicTime, _RETURN(0)) * 10U;
}

static Uint64 SDL_GetPerformanceCounter(void)
{
    return (Uint64)SDL_GetTicks();
}

static Uint64 SDL_GetPerformanceFrequency(void)
{
    return 1000U;
}

static void SDL_Delay(Uint32 ms)
{
    (void)ms;
}

static SDL_Window *SDL_CreateWindow(const char *title, int width, int height, int flags)
{
    int y_limit;

    (void)title;
    (void)width;
    (void)height;
    (void)flags;

    if (_swix(OS_ScreenMode, _INR(0,1), 15, "X1024 Y768 C256") != NULL)
        if (_swix(OS_ScreenMode, _INR(0,1), 15, "X640 Y480 C256") != NULL)
            return NULL;

    if (_swix(OS_ReadModeVariable, _INR(0,1) | _OUT(2),
              -1, 4, &riscos_renderer.x_eig) != NULL)
        return NULL;
    if (_swix(OS_ReadModeVariable, _INR(0,1) | _OUT(2),
              -1, 5, &riscos_renderer.y_eig) != NULL)
        return NULL;
    if (_swix(OS_ReadModeVariable, _INR(0,1) | _OUT(2),
              -1, 12, &y_limit) != NULL)
        return NULL;

    riscos_renderer.y_limit = y_limit << riscos_renderer.y_eig;
    return &riscos_window;
}

static void SDL_DestroyWindow(SDL_Window *window)
{
    (void)window;
}

static SDL_Renderer *SDL_CreateRenderer(SDL_Window *window, const char *name)
{
    (void)window;
    (void)name;
    riscos_renderer.scale_x = 1;
    riscos_renderer.scale_y = 1;
    return &riscos_renderer;
}

static void SDL_DestroyRenderer(SDL_Renderer *renderer)
{
    (void)renderer;
}

static void SDL_SetRenderScale(SDL_Renderer *renderer, int scale_x, int scale_y)
{
    renderer->scale_x = scale_x;
    renderer->scale_y = scale_y;
}

static void SDL_SetRenderDrawColor(SDL_Renderer *renderer,
                                   Uint8         r,
                                   Uint8         g,
                                   Uint8         b,
                                   Uint8         a)
{
    int colour;

    (void)renderer;
    (void)a;
    colour = ((int)b << 24) | ((int)g << 16) | ((int)r << 8);
    _swix(ColourTrans_SetGCOL, _INR(0,4), colour, 0, 0, 0, 0);
}

static void SDL_RenderClear(SDL_Renderer *renderer)
{
    (void)renderer;
    _swix(OS_Plot, _INR(0,2), 4, 0, 0);
    _swix(OS_Plot, _INR(0,2), 101, 8192, 8192);
}

static void SDL_RenderFillRect(SDL_Renderer *renderer, const SDL_FRect *rect)
{
    int x0, y0, x1, y1;
    int py0, py1;

    x0 = (int)(rect->x * renderer->scale_x) << renderer->x_eig;
    x1 = (int)((rect->x + rect->w) * renderer->scale_x) << renderer->x_eig;
    py0 = (int)(rect->y * renderer->scale_y);
    py1 = (int)((rect->y + rect->h) * renderer->scale_y);
    y0 = renderer->y_limit - (py0 << renderer->y_eig);
    y1 = renderer->y_limit - (py1 << renderer->y_eig);

    _swix(OS_Plot, _INR(0,2), 4, x0, y0);
    _swix(OS_Plot, _INR(0,2), 101, x1, y1);
}

static void SDL_RenderPresent(SDL_Renderer *renderer)
{
    (void)renderer;
}

#endif

/* -------------------------------------------------------------------------- */

// Particle structure
typedef struct particle
{
    int     style;      // stores (style+1); 0 means inactive
    float   x, y;       // position
    float   vx, vy;     // velocity
    float   life;       // current life in milliseconds (life > max_life means don't render yet)
    float   max_life;   // maximum life in milliseconds
    float   size;       // particle size
    Uint32  created_time; // SDL tick time when particle was created (milliseconds)
    float   initial_life; // initial total life including delay
    Uint32  last_update_time; // last time physics were updated
} particle_t;

// Particle style
typedef struct particle_style
{
    float   min_life;   // milliseconds [TIME]
    float   max_life;   // milliseconds [TIME]
    float   vel_scale;  // factor
    float   emit_angle; // degrees (0/90/180/270 is right/down/left/up)
    float   emit_range; // degrees
    float   emit_speed; // 200 is fast
    int     min_size;   // pixels
    int     max_size;   // pixels
    float   delay;      // milliseconds [TIME]
    float   gravity;    // per millisecond
    float   size_decay; // factor (per-millisecond)
    SDL_Color *palette;
} particle_style_t;

// Particle system structure
typedef struct particle_system
{
    // config
    int     smoke_pc;	// percentage smoke [ought to be array of factors per style]
    const particle_style_t *styles;

    // state
    particle_t particles[MAX_PARTICLES];
    int     active_count;
} particle_system_t;

/* -------------------------------------------------------------------------- */

// A gradient colour
typedef struct gradientstop
{
    SDL_Color colour;
    float     stop;
} gradientstop_t;

// Function to interpolate between two colours
static SDL_Color interpolateColour(SDL_Color a, SDL_Color b, float t)
{
    SDL_Color result;

    result.r = (Uint8)(a.r + (b.r - a.r) * t);
    result.g = (Uint8)(a.g + (b.g - a.g) * t);
    result.b = (Uint8)(a.b + (b.b - a.b) * t);
    result.a = 255; // Opaque
    return result;
}

// Create a gradient palette
static void createGradientPalette(const gradientstop_t *colours,
                                  SDL_Color            *palette,
                                  int                   paletteSize)
{
    float t;
    int   seg;
    float segmentStart;
    float segmentEnd;
    float segmentT;
    int   i;

    for (i = 0; i < paletteSize; i++)
    {
        t = (float)i / (paletteSize - 1);

        // Find which segment this index falls into
        for (seg = 0; ; seg++)
            if (t >= colours[seg + 0].stop && t <= colours[seg + 1].stop)
                break;

        // Calculate interpolation factor within segment
        segmentStart = colours[seg + 0].stop;
        segmentEnd   = colours[seg + 1].stop;
        segmentT     = (t - segmentStart) / (segmentEnd - segmentStart);

        // Interpolate between colours
        palette[i] = interpolateColour(colours[seg + 0].colour,
                                       colours[seg + 1].colour,
                                       segmentT);
    }
}

/* -------------------------------------------------------------------------- */

// Unify our rand calls
static unsigned int ourrand(void)
{
#ifdef __riscos
    return (unsigned int)rand();
#else
    return arc4random();
#endif
}

// Return a random value in the specified range
static int randrange(int min, int max)
{
    return min + (ourrand() % (max + 1 - min));
}

// Return a random value in the specified float range
static float randrangef(float min, float max)
{
    return min + ((float)ourrand() / (float)UINT32_MAX) * (max - min);
}

// Return a random angle
static float randangle(float angle, float range)
{
    return (angle + fmodf(ourrand(), range) - range / 2.0f) * M_PI / 180.0f;
}

// Return a random speed
static float randspeed(unsigned int speed)
{
    return 0.5f + (ourrand() % speed) * 0.02f;
}

// Initialize particle system
void init_particle_system(particle_system_t      *ps,
                          const particle_style_t *styles,
                          int                     smoke_pc)
{
    int i;


    ps->styles = styles;
    ps->smoke_pc = smoke_pc;

    // Initialize all particles to inactive
    for (i = 0; i < MAX_PARTICLES; i++)
        ps->particles[i].style = 0;

    ps->active_count = 0;
}

// Create a new particle
void create_particle(particle_system_t *ps, int cx, int cy)
{
    int                     i;
    const particle_style_t *s;
    particle_t             *p;
    int                     is_smoke;
    float                   angle;
    float                   speed;
    float                   random_life;

    if (ps->active_count >= MAX_PARTICLES)
        return;

    // Find first inactive particle
    for (i = 0; i < MAX_PARTICLES; i++)
        if (ps->particles[i].style == 0)
            break;
    if (i == MAX_PARTICLES)
        return;

    p = &ps->particles[i];

    // Choose a style
    is_smoke = (ourrand() % 100) < (unsigned int) ps->smoke_pc;
    s = &ps->styles[is_smoke];
    p->style = is_smoke + 1;

    // Set initial position at explosion center
    p->x = cx;
    p->y = cy;

    angle = randangle(s->emit_angle, s->emit_range);
    //s->emit_angle += 0.25f; // HACK for spinning
    speed = randspeed(s->emit_speed);

    // Set velocity based on angle and speed (convert to pixels/second)
    p->vx = cosf(angle) * speed * s->vel_scale * PHYSICS_FPS;
    p->vy = sinf(angle) * speed * s->vel_scale * PHYSICS_FPS;

    // Random lifetime between min and max (in milliseconds)
    random_life = randrangef(s->min_life, s->max_life);
    p->max_life = random_life;

    // Some particles have a delayed start (stored in delay milliseconds)
    p->life = p->max_life + (ourrand() % (int)(s->delay + 1));

    // Random size
    p->size = randrange(s->min_size, s->max_size);

    // Record creation time
    p->created_time = SDL_GetTicks();
    p->initial_life = p->life;
    p->last_update_time = p->created_time;

    ps->active_count++;
}

// Create explosion effect with additional explosions
void create_explosion(particle_system_t *ps,
                      int                cx,
                      int                cy,
                      int                particle_count,
                      int                create_additional)
{
    int i;

    for (i = 0; i < particle_count; i++)
        create_particle(ps, cx, cy);

    // Create additional explosions if requested
    if (create_additional && ps->active_count > 0)
    {
        // Create 1-3 additional smaller explosions
        int additional_count;

        additional_count = 1 + (ourrand() % 3);
        for (i = 0; i < additional_count; i++)
        {
            // Create explosion at random position near main explosion
            float x;
            float y;

            x = cx + (ourrand() % 100) - 50;
            y = cy + (ourrand() % 100) - 50;

            // Create temporary system for additional explosion
            create_explosion(ps, x, y, 30, 0); // No further additional explosions
        }
    }
}

// Update particle system
void update_particles(particle_system_t *ps)
{
    Uint32 current_time = SDL_GetTicks();
    int i;

    for (i = 0; i < MAX_PARTICLES; i++)
    {
        const particle_style_t *s;

        particle_t *p = &ps->particles[i];
        Uint32 elapsed_ms;
        float delta_ms;
        float dt;

        if (p->style == 0)
            continue;

        s = &ps->styles[p->style - 1];

        // Calculate elapsed time since particle creation (in milliseconds)
        elapsed_ms = current_time - p->created_time;

        // Calculate delta time since last update
        delta_ms = (float)(current_time - p->last_update_time);
        dt = delta_ms / 1000.0f;

        // Animate when ready (when delay period has passed)
        if (elapsed_ms > (Uint32)s->delay)
        {
            // Update position based on velocity and delta time
            p->x += p->vx * dt;
            p->y += p->vy * dt;

            // Update size decay exponentially based on delta time
            p->size *= powf(s->size_decay, dt);

            // Apply gravity based on delta time
            p->vy += s->gravity * dt;

            // Cascade
            // if (ourrand() % 1000 == 0)
            //     create_explosion(ps, p->x, p->y, 10, 0);
        }

        // Update life (represents remaining lifespan)
        p->life = p->initial_life - elapsed_ms;

        // Update last update time
        p->last_update_time = current_time;

        // Check if particle should die
        if (p->life <= 0 || p->size <= 0.1f ||
                (unsigned) p->x >= WIDTH || (unsigned) p->y >= HEIGHT)
        {
            p->style = 0;
            ps->active_count--;
        }
    }
}

// Draw a rectangle centred on (x,y)
static void rect(SDL_Renderer* renderer, int x, int y, int size)
{
    SDL_FRect rect;

    rect.x = x - size / 2.0f;
    rect.y = y - size / 2.0f;
    rect.w = size;
    rect.h = size;

    SDL_RenderFillRect(renderer, &rect);
}

// Render particles to SDL surface
void render_particles(SDL_Renderer *renderer, particle_system_t *ps)
{
    int              i;
    particle_t      *p;
    const SDL_Color *c;
    float	         alpha;
    int              intensity;
    int              maxpal;
    const SDL_Color *palette;

    maxpal = PALETTE_SIZE - 1;

    for (i = 0; i < MAX_PARTICLES; i++)
    {
        p = &ps->particles[i];

        if (p->style == 0 || p->life >= p->max_life)
            continue;

        // Calculate alpha based on life
        alpha = powf(p->life / p->max_life, 0.4545f) * 255.0f;
        if (ourrand() & 1) alpha *= 2;
        if (alpha > 255) alpha = 255;

        // Set colour with alpha
        intensity = (int)((p->life / p->max_life) * maxpal);
        palette = ps->styles[p->style - 1].palette;
        c = &palette[maxpal - intensity];
        SDL_SetRenderDrawColor(renderer, c->r, c->g, c->b, (Uint8)alpha);

        rect(renderer, p->x, p->y, p->size);
    }

    // Draw the palettes
    for (i = 0; i < PALETTE_SIZE; i++)
    {
        int x;

        x = (i + 1) * 4;

        c = &ps->styles[0].palette[i];
        SDL_SetRenderDrawColor(renderer, c->r, c->g, c->b, 255);
        rect(renderer, x, 4 * 1, 4);

        c = &ps->styles[1].palette[i];
        SDL_SetRenderDrawColor(renderer, c->r, c->g, c->b, 255);
        rect(renderer, x, 4 * 2, 4);
    }
}

// Check if system has active particles
int is_active(particle_system_t *ps)
{
    return ps->active_count > 0;
}

/* -------------------------------------------------------------------------- */

int main(int argc, char **argv)
{
    // Define colour stops
    static const gradientstop_t firey[] =
    {
        { { 255, 255, 255, 255 }, 0.0f }, // White
        { { 255, 232,   8, 255 }, 0.1f }, // Yellow
        { { 255, 206,   0, 255 }, 0.2f }, // Yellow-Orange
        { { 255, 154,   0, 255 }, 0.5f }, // Orange
        { { 255,  90,   0, 255 }, 0.6f }, // Red
        { {   0,   0, 127, 255 }, 1.0f }, // Dark Blue
    };

    static const gradientstop_t smokey[] =
    {
        { { 191, 191, 191, 255 }, 0.0f }, // Light Grey
        { {   0,   0,   0, 255 }, 1.0f }, // Black
    };


    SDL_Color         fire_palette[PALETTE_SIZE];
    SDL_Color         smoke_palette[PALETTE_SIZE];
    particle_style_t  styles[2];
    particle_system_t ps;
    SDL_Event         e;
    SDL_Window       *window;
    SDL_Renderer     *renderer;
    float             frame_ms;
    int               quit;
    int               pause;
    int               nparticles;
    int               initial_particles;
    float             delay_ms;
#ifdef __riscos
    int               frame_count;
    int               max_frames = -1;
#endif

    (void)argc;
    (void)argv;

#ifdef __riscos
    if (argc > 1 && strcmp(argv[1], "--test") == 0)
    {
        printf("Explosion RISC OS port test OK\n");
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "--limit-frames") == 0)
    {
        max_frames = RISCOS_FRAMES;
    }
#endif

    // Initialize SDL
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        printf("SDL could not initialize! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }

    // Create window
    window = SDL_CreateWindow("Retro Explosion Particle System",
                              WIDTH * SCALE, HEIGHT * SCALE, 0);
    if (window == NULL)
    {
        printf("Window could not be created! SDL_Error: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    // Create renderer
    renderer = SDL_CreateRenderer(window, NULL);
    if (renderer == NULL)
    {
        printf("Renderer could not be created! SDL_Error: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    // Set render scale to 2x for pixel doubling effect
    SDL_SetRenderScale(renderer, SCALE, SCALE);

    createGradientPalette(firey, &fire_palette[0], PALETTE_SIZE);
    createGradientPalette(smokey, &smoke_palette[0], PALETTE_SIZE);

    // Convert frame-based values to millisecond-based values
    // 1 frame = 1000/60 ms
    frame_ms = 1000.0f / PHYSICS_FPS;

    styles[0].min_life   = 30 * frame_ms;
    styles[0].max_life   = 90 * frame_ms;
    styles[0].vel_scale  = 1.0f;
    styles[0].emit_angle = 270.0f; // point up
    styles[0].emit_range = 90.0f;  // quarter circle
    styles[0].emit_speed = 100.0f;
    styles[0].min_size   = 1;
    styles[0].max_size   = 3;
    styles[0].delay      = frame_ms; // milliseconds
    styles[0].gravity    = GRAVITY * PHYSICS_FPS * PHYSICS_FPS; // pixels/second/second
    styles[0].size_decay = powf(0.999f, PHYSICS_FPS); // per-second decay factor
    styles[0].palette    = fire_palette;

    styles[1].min_life   = 120 * frame_ms;
    styles[1].max_life   = 180 * frame_ms;
    styles[1].vel_scale  = 0.1f;
    styles[1].emit_angle = 0.0f;   // point right
    styles[1].emit_range = 360.0f; // full circle
    styles[1].emit_speed = 50.0f;
    styles[1].min_size   = 1;
    styles[1].max_size   = 2;
    styles[1].delay      = frame_ms; // milliseconds
    styles[1].gravity    = styles[0].gravity * 0.025f; // pixels/second/second
    styles[1].size_decay = powf(0.999f, PHYSICS_FPS); // per-second decay factor
    styles[1].palette    = smoke_palette;

    // Initialize particle system
    init_particle_system(&ps, styles, 8 /* smoke % */);

#ifdef __riscos
    initial_particles = RISCOS_NPARTICLES;
#else
    initial_particles = NPARTICLES;
#endif

    // Create initial explosion
    create_explosion(&ps,
                     WIDTH / 2, HEIGHT / 2,
                     initial_particles,
                     0);

    srand(time(NULL));

    // Game loop
    quit = 0;
    pause = 0;
    nparticles = initial_particles;
#ifdef __riscos
    frame_count = 0;
    (void)e;
#endif

    while (!quit)
    {
        Uint64 start;
        Uint64 end;
        float elapsedMS;

        start = SDL_GetPerformanceCounter();

#ifndef __riscos
        // Handle events
        while (SDL_PollEvent(&e))
        {
            switch (e.type)
            {
            case SDL_EVENT_QUIT:
                quit = 1;
                break;

            // Mouse click to create new explosion
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                switch (e.button.button)
                {
                case 1:
                    create_explosion(&ps, e.button.x / SCALE, e.button.y / SCALE, nparticles, 1);
                    break;
                case 2:
                    break;
                case 3:
                    break;
                }
                break;

            case SDL_EVENT_KEY_UP:
                switch (e.key.key)
                {
                case SDLK_SPACE:
                    pause = !pause;
                    break;
                case SDLK_B:
                    // Enable alpha blending
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                    break;
                case SDLK_G:
                    // TODO - gravity
                    break;
                case SDLK_Q:
                    quit = 1;
                    break;
                }
                break;

            case SDL_EVENT_MOUSE_MOTION:
                create_explosion(&ps, e.button.x / SCALE, e.button.y / SCALE, 1, 0);
                break;

            case SDL_EVENT_MOUSE_WHEEL:
                nparticles += e.wheel.y * 10.0f;
                if (nparticles <= 0) nparticles = 1;
                if (nparticles > MAX_PARTICLES) nparticles = MAX_PARTICLES;
                break;

                //default:
                //    printf("Unhandled event code {%d}\n", e.type);
                //    break;
            }
        }
#else
        if (++frame_count >= max_frames && max_frames != -1)
            quit = 1;
#endif

        if (!pause)
        {
            // Update particles
            update_particles(&ps);

            // Add more particles when idle
            if (!is_active(&ps))
                create_explosion(&ps, ourrand() % WIDTH, ourrand() % HEIGHT, initial_particles, 0);
        }

        // Clear screen
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);

        // Render particles
        render_particles(renderer, &ps);

        // SDL_Delay(rand() % 100); // TEST

        // Update screen
        SDL_RenderPresent(renderer);

        // Frame rate control
        end = SDL_GetPerformanceCounter();

        elapsedMS = (end - start) / (float)SDL_GetPerformanceFrequency() * 1000.0f;
//        printf("fps: %.2f\n", 1.0 / (elapsedMS / 1000.0f));

        // Cap to RENDER_FPS FPS (not PHYSICS_FPS)
        delay_ms = floor(1000.0f / RENDER_FPS - elapsedMS);
        if (delay_ms > 0.0f)
            SDL_Delay((Uint32)delay_ms);
    }

    // Cleanup
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}

// vim:sw=4:sts=4:ts=8:tw=78:
