/*
 * cyplot + SDL3: an interactive plot viewer.
 * SPDX-License-Identifier: MIT
 *
 * Keys: 1-4 switch plots, S saves the current plot as PNG, Esc quits.
 * The plot is re-rendered whenever the window's pixel size changes, at the
 * window's pixel density (dpi = 96 x density), so it stays sharp on
 * high-DPI screens. cyplot images are RGBA bytes, i.e. SDL_PIXELFORMAT_RGBA32.
 *
 *   ./sdl3_viewer                      interactive
 *   ./sdl3_viewer --screenshot out.png render once through SDL, save, exit
 */
#include <SDL3/SDL.h>
/* SDL_main.h defines WinMain etc. without prototypes on Windows */
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-prototypes"
#endif
#include <SDL3/SDL_main.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include <stdio.h>
#include <string.h>

#include "cyplot.h"

#define NPLOTS 4

static Plot *make_plot(int i)
{
    switch (i) {
    case 0:
        return cyplot(mpg, aes("displ", "hwy", .colour = "class"))
            ->geom_point(.size = 2)
            ->labs(.title = "1: mpg - engine size vs. highway mileage", .x = "Displacement (L)",
                   .y = "Highway MPG")
            ->$$;
    case 1:
        return cyplot(mpg, aes("class", .fill = "drv"))
            ->geom_bar()
            ->labs(.title = "2: cars per class and drive")
            ->theme_minimal(13)
            ->theme(.legend_position = "bottom")
            ->$$;
    case 2:
        return cyplot(mpg, aes("displ", "hwy", .colour = "drv"))
            ->geom_point()
            ->facet_wrap("~ class")
            ->labs(.title = "3: facets")
            ->theme_bw()
            ->$$;
    default:
        return cyplot(iris, aes("Sepal.Length", "Petal.Length", .colour = "Petal.Width"))
            ->geom_point(.size = 3, .alpha = 0.8)
            ->labs(.title = "4: iris with a colour bar")
            ->theme_classic()
            ->$$;
    }
}

/* Renders plot `p` into a new texture matching the window's pixel size. */
static SDL_Texture *render_plot(SDL_Renderer *ren, SDL_Window *win, Plot *p)
{
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(win, &w, &h);
    float density = SDL_GetWindowPixelDensity(win);
    if (density <= 0) density = 1;
    Image *img = $(p)->render_dpi(w, h, 96.0 * density);
    if (!img) {
        fprintf(stderr, "render failed: %s\n", cyplot_last_error());
        cyplot_clear_error();
        return NULL;
    }
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                         img->width, img->height);
    if (tex) SDL_UpdateTexture(tex, NULL, img->pixels, img->stride);
    image_free(img);
    return tex;
}

/* Reads the renderer's pixels back and saves them with cyplot's PNG writer. */
static int save_screen(SDL_Renderer *ren, const char *path)
{
    SDL_Surface *s = SDL_RenderReadPixels(ren, NULL);
    if (!s) return -1;
    SDL_Surface *rgba = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(s);
    if (!rgba) return -1;
    CyImage img = { rgba->w, rgba->h, rgba->pitch, (uint8_t *)rgba->pixels };
    int rc = image_save_png(&img, path);
    SDL_DestroySurface(rgba);
    return rc;
}

int main(int argc, char **argv)
{
    const char *screenshot = NULL;
    for (int i = 1; i + 1 < argc; i++)
        if (strcmp(argv[i], "--screenshot") == 0) screenshot = argv[i + 1];

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *win = NULL;
    SDL_Renderer *ren = NULL;
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (screenshot) flags |= SDL_WINDOW_HIDDEN;
    if (!SDL_CreateWindowAndRenderer("cyplot viewer", 900, 650, flags, &win, &ren)) {
        fprintf(stderr, "SDL_CreateWindowAndRenderer: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    Plot *plots[NPLOTS];
    for (int i = 0; i < NPLOTS; i++) plots[i] = make_plot(i);
    int current = 0, dirty = 1, running = 1, status = 0;
    SDL_Texture *tex = NULL;

    while (running) {
        if (dirty) {
            if (tex) SDL_DestroyTexture(tex);
            tex = render_plot(ren, win, plots[current]);
            dirty = 0;
        }
        SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
        SDL_RenderClear(ren);
        if (tex) SDL_RenderTexture(ren, tex, NULL, NULL);
        if (screenshot) { /* non-interactive: one frame, read back, exit */
            status = save_screen(ren, screenshot) == 0 ? 0 : 1;
            if (status) fprintf(stderr, "screenshot failed: %s\n", SDL_GetError());
            else printf("wrote %s\n", screenshot);
            break;
        }
        SDL_RenderPresent(ren);

        SDL_Event e;
        if (!SDL_WaitEvent(&e)) break;
        do {
            switch (e.type) {
            case SDL_EVENT_QUIT:
                running = 0;
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                dirty = 1;
                break;
            case SDL_EVENT_KEY_DOWN:
                if (e.key.key == SDLK_ESCAPE) running = 0;
                else if (e.key.key >= SDLK_1 && e.key.key < SDLK_1 + NPLOTS) {
                    current = (int)(e.key.key - SDLK_1);
                    dirty = 1;
                } else if (e.key.key == SDLK_S) {
                    char name[64];
                    snprintf(name, sizeof name, "cyplot_%d.png", current + 1);
                    int w = 0, h = 0;
                    SDL_GetWindowSizeInPixels(win, &w, &h);
                    if ($(plots[current])->save_png(name, w, h) == 0) printf("saved %s\n", name);
                }
                break;
            default:
                break;
            }
        } while (SDL_PollEvent(&e));
    }

    if (tex) SDL_DestroyTexture(tex);
    for (int i = 0; i < NPLOTS; i++) cyplot_free(plots[i]);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return status;
}
