/*************************************************************************
 *           Atrinik, a Multiplayer Online Role Playing Game             *
 *                                                                       *
 *   Copyright (C) 2026 Atrinik Development Team                         *
 *                                                                       *
 * This program is free software; you can redistribute it and/or modify  *
 * it under the terms of the GNU General Public License as published by  *
 * the Free Software Foundation; either version 2 of the License, or     *
 * (at your option) any later version.                                   *
 ************************************************************************/

#include <global.h>

SDL_Surface *ScreenSurface = NULL;

#define TEST_CHECK(condition)                                                                    \
    do {                                                                                         \
        if (!(condition)) {                                                                      \
            fprintf(stderr, "Test check failed at %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            abort();                                                                             \
        }                                                                                        \
    } while (0)

static void test_packed_indexed_conversion(void) {
    SDL_Surface *surface = SDL_CreateSurface(2, 1, SDL_PIXELFORMAT_INDEX4MSB);
    TEST_CHECK(surface != NULL);
    TEST_CHECK(!surface_pixel_visible(surface, 0, 0));

    SDL_Color colors[16] = {{0}};
    colors[0] = (SDL_Color){255, 0, 255, SDL_ALPHA_TRANSPARENT};
    colors[1] = (SDL_Color){240, 10, 20, SDL_ALPHA_OPAQUE};
    SDL_Palette *palette = SDL_CreatePalette(arraysize(colors));
    TEST_CHECK(palette != NULL);
    TEST_CHECK(SDL_SetPaletteColors(palette, colors, 0, arraysize(colors)));
    TEST_CHECK(SDL_SetSurfacePalette(surface, palette));
    SDL_DestroyPalette(palette);
    ((Uint8 *)surface->pixels)[0] = 0x10;

    TEST_CHECK(surface_ensure_blittable(&surface));
    const SDL_PixelFormatDetails *details = SDL_GetPixelFormatDetails(surface->format);
    TEST_CHECK(details != NULL);
    TEST_CHECK(details->bits_per_pixel == sizeof(Uint32) * 8);

    Uint8 red, green, blue, alpha;
    TEST_CHECK(SDL_ReadSurfacePixel(surface, 0, 0, &red, &green, &blue, &alpha));
    TEST_CHECK(red == 240 && green == 10 && blue == 20 && alpha == SDL_ALPHA_OPAQUE);
    TEST_CHECK(SDL_ReadSurfacePixel(surface, 1, 0, &red, &green, &blue, &alpha));
    TEST_CHECK(alpha == SDL_ALPHA_TRANSPARENT);

    SDL_Surface *destination = SDL_CreateSurface(2, 1, SDL_PIXELFORMAT_XRGB8888);
    TEST_CHECK(destination != NULL);
    TEST_CHECK(SDL_FillSurfaceRect(destination, NULL, surface_map_rgb(destination, 1, 2, 3)));
    TEST_CHECK(SDL_BlitSurface(surface, NULL, destination, NULL));
    TEST_CHECK(SDL_ReadSurfacePixel(destination, 0, 0, &red, &green, &blue, &alpha));
    TEST_CHECK(red == 240 && green == 10 && blue == 20);
    TEST_CHECK(SDL_ReadSurfacePixel(destination, 1, 0, &red, &green, &blue, &alpha));
    TEST_CHECK(red == 1 && green == 2 && blue == 3);

    SDL_DestroySurface(destination);
    SDL_DestroySurface(surface);
}

static SDL_Surface *load_fixture(const char *name, int expected_bits) {
    char path[1024];
    int length = snprintf(path, sizeof(path), "%s/%s", ATRINIK_TEST_SOURCE_DIR, name);
    TEST_CHECK(length > 0 && (size_t)length < sizeof(path));

    SDL_Surface *surface = IMG_Load(path);
    TEST_CHECK(surface != NULL);
    const SDL_PixelFormatDetails *details = SDL_GetPixelFormatDetails(surface->format);
    TEST_CHECK(details != NULL && details->bits_per_pixel == expected_bits);
    TEST_CHECK(SDL_GetSurfacePalette(surface) != NULL);
    return surface;
}

static void test_indexed_png(const char *name, int expected_bits) {
    SDL_Surface *surface = load_fixture(name, expected_bits);
    TEST_CHECK(surface_ensure_blittable(&surface));

    const SDL_PixelFormatDetails *details = SDL_GetPixelFormatDetails(surface->format);
    TEST_CHECK(details != NULL && details->bits_per_pixel == sizeof(Uint32) * 8);
    TEST_CHECK(SDL_GetSurfacePalette(surface) == NULL);

    SDL_Rect bounds;
    TEST_CHECK(surface_visible_bounds(surface, &bounds));
    TEST_CHECK(bounds.w > 0 && bounds.h > 0);
    TEST_CHECK(bounds.x >= 0 && bounds.y >= 0);
    TEST_CHECK(bounds.x + bounds.w <= surface->w && bounds.y + bounds.h <= surface->h);

    int transparent_x = -1;
    int transparent_y = -1;
    for (int y = 0; y < surface->h && transparent_x < 0; y++) {
        for (int x = 0; x < surface->w; x++) {
            if (!surface_pixel_visible(surface, x, y)) {
                transparent_x = x;
                transparent_y = y;
                break;
            }
        }
    }
    TEST_CHECK(transparent_x >= 0 && transparent_y >= 0);

    SDL_Surface *destination = SDL_CreateSurface(surface->w, surface->h, SDL_PIXELFORMAT_XRGB8888);
    TEST_CHECK(destination != NULL);
    TEST_CHECK(SDL_FillSurfaceRect(destination, NULL, surface_map_rgb(destination, 1, 2, 3)));
    TEST_CHECK(SDL_BlitSurface(surface, NULL, destination, NULL));

    Uint8 red, green, blue, alpha;
    TEST_CHECK(SDL_ReadSurfacePixel(destination,
                                    transparent_x,
                                    transparent_y,
                                    &red,
                                    &green,
                                    &blue,
                                    &alpha));
    TEST_CHECK(red == 1 && green == 2 && blue == 3);

    SDL_DestroySurface(destination);
    SDL_DestroySurface(surface);
}

static void test_legacy_texture_transparency(void) {
    char path[1024];
    int length = snprintf(path, sizeof(path), "%s/textures/invslot.png", ATRINIK_TEST_SOURCE_DIR);
    TEST_CHECK(length > 0 && (size_t)length < sizeof(path));
    SDL_Surface *surface = IMG_Load(path);
    TEST_CHECK(surface != NULL);

    Uint32 color_key;
    TEST_CHECK(!SDL_GetSurfaceColorKey(surface, &color_key));
    TEST_CHECK(surface_set_transparent_black(surface));

    SDL_Surface *converted = surface_to_display_alpha(surface);
    TEST_CHECK(converted != NULL);
    TEST_CHECK(!surface_pixel_visible(converted, converted->w / 2, converted->h / 2));
    TEST_CHECK(surface_pixel_visible(converted, 0, 0));

    SDL_DestroySurface(converted);
    SDL_DestroySurface(surface);

    length = snprintf(path, sizeof(path), "%s/textures/apply.png", ATRINIK_TEST_SOURCE_DIR);
    TEST_CHECK(length > 0 && (size_t)length < sizeof(path));
    surface = IMG_Load(path);
    TEST_CHECK(surface != NULL);
    TEST_CHECK(surface_set_transparent_black(surface));
    converted = surface_to_display_alpha(surface);
    TEST_CHECK(converted != NULL);
    TEST_CHECK(surface_pixel_visible(converted, converted->w / 2, converted->h / 2));
    SDL_DestroySurface(converted);
    SDL_DestroySurface(surface);
}

static void test_visible_bounds(void) {
    SDL_Surface *surface = SDL_CreateSurface(5, 6, SDL_PIXELFORMAT_RGBA32);
    TEST_CHECK(surface != NULL);
    TEST_CHECK(SDL_FillSurfaceRect(surface, NULL, surface_map_rgba(surface, 0, 0, 0, 0)));

    SDL_Rect bounds;
    TEST_CHECK(!surface_visible_bounds(surface, &bounds));
    TEST_CHECK(bounds.x == 0 && bounds.y == 0 && bounds.w == 0 && bounds.h == 0);

    TEST_CHECK(SDL_WriteSurfacePixel(surface, 1, 2, 10, 20, 30, SDL_ALPHA_OPAQUE));
    TEST_CHECK(SDL_WriteSurfacePixel(surface, 3, 4, 40, 50, 60, SDL_ALPHA_OPAQUE));
    TEST_CHECK(surface_visible_bounds(surface, &bounds));
    TEST_CHECK(bounds.x == 1 && bounds.y == 2 && bounds.w == 3 && bounds.h == 3);

    SDL_DestroySurface(surface);
}

static void test_wide_truecolor_conversion(void) {
    SDL_Surface *surface = SDL_CreateSurface(2, 1, SDL_PIXELFORMAT_RGBA64);
    TEST_CHECK(surface != NULL);
    TEST_CHECK(SDL_WriteSurfacePixel(surface, 0, 0, 10, 20, 30, SDL_ALPHA_TRANSPARENT));
    TEST_CHECK(SDL_WriteSurfacePixel(surface, 1, 0, 40, 50, 60, SDL_ALPHA_OPAQUE));
    TEST_CHECK(!surface_pixel_visible(surface, 0, 0));
    TEST_CHECK(surface_pixel_visible(surface, 1, 0));

    TEST_CHECK(surface_ensure_blittable(&surface));
    TEST_CHECK(surface->format == SDL_PIXELFORMAT_RGBA32);
    TEST_CHECK(!surface_pixel_visible(surface, 0, 0));
    TEST_CHECK(surface_pixel_visible(surface, 1, 0));

    SDL_DestroySurface(surface);
}

static void test_darken_preserves_alpha(void) {
    SDL_Surface *surface = SDL_CreateSurface(2, 1, SDL_PIXELFORMAT_RGBA32);
    TEST_CHECK(surface != NULL);
    TEST_CHECK(SDL_WriteSurfacePixel(surface, 0, 0, 100, 150, 200, SDL_ALPHA_TRANSPARENT));
    TEST_CHECK(SDL_WriteSurfacePixel(surface, 1, 0, 100, 150, 200, 200));

    TEST_CHECK(surface_darken_preserve_alpha(surface, 128));

    Uint8 red, green, blue, alpha;
    TEST_CHECK(SDL_ReadSurfacePixel(surface, 0, 0, &red, &green, &blue, &alpha));
    TEST_CHECK(red == 50 && green == 75 && blue == 100 && alpha == SDL_ALPHA_TRANSPARENT);
    TEST_CHECK(SDL_ReadSurfacePixel(surface, 1, 0, &red, &green, &blue, &alpha));
    TEST_CHECK(red == 50 && green == 75 && blue == 100 && alpha == 200);

    SDL_DestroySurface(surface);
}

int main(void) {
    test_packed_indexed_conversion();
    test_indexed_png("textures/warn_food.png", 4);
    test_indexed_png("textures/paralyzed.png", 8);
    test_legacy_texture_transparency();
    test_visible_bounds();
    test_wide_truecolor_conversion();
    test_darken_preserves_alpha();
    return 0;
}
