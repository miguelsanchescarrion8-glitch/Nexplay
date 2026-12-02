/*
 * NexPlay v0.02 - PS3 Homebrew
 * Base grafica nativa para PSL1GHT.
 * Inspiracao visual: interface moderna de console, com identidade propria.
 *
 * Recursos desta versao:
 * - Inicializacao visual de aproximadamente 3 segundos.
 * - Framebuffer duplo com sincronizacao vertical.
 * - Navegacao pelo direcional do DualShock 3.
 * - Callback de sistema para tratar a saida pelo XMB.
 * - Renderizacao apenas quando a tela muda, reduzindo trabalho da CPU.
 */

#include <ppu-lv2.h>
#include <sysutil/sysutil.h>
#include <sysutil/video.h>
#include <rsx/gcm_sys.h>
#include <rsx/rsx.h>
#include <io/pad.h>

#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NEXPLAY_VERSION       "V0.02"
#define HOST_SIZE             (1024 * 1024)
#define COMMAND_BUFFER_SIZE   (1024 * 1024)
#define FRAMEBUFFER_COUNT     2
#define BOOT_FRAMES           180   /* ~3 segundos a 60 Hz */
#define RSX_LABEL_INDEX       255

/* Cores no formato XRGB (0x00RRGGBB). */
#define COLOR_BG              0x00070D19
#define COLOR_BG_BOTTOM       0x00040A14
#define COLOR_PANEL           0x00101D31
#define COLOR_PANEL_SELECTED  0x00152E4D
#define COLOR_BLUE            0x003B82F6
#define COLOR_CYAN            0x0046D9FF
#define COLOR_WHITE           0x00F3F7FF
#define COLOR_MUTED           0x008CA6C7
#define COLOR_DARK            0x00050B15
#define COLOR_TRACK           0x001B2B40

#define MENU_ITEMS 3

typedef struct NexBuffer {
    u32 *pixels;
    u32 width;
    u32 height;
    u32 pitch;
    u32 offset;
    u32 id;
    int allocated;
} NexBuffer;

static volatile int g_exit_requested = 0;
static volatile int g_xmb_open = 0;
static volatile int g_redraw_requested = 0;

/* 3x5 bitmap font: A-Z, then 0-9. Each row uses the lowest 3 bits. */
static const u8 FONT_3X5[36][5] = {
    {7,5,7,5,5}, {6,5,6,5,6}, {7,4,4,4,7}, {6,5,5,5,6},
    {7,4,6,4,7}, {7,4,6,4,4}, {7,4,5,5,7}, {5,5,7,5,5},
    {7,2,2,2,7}, {1,1,1,5,7}, {5,5,6,5,5}, {4,4,4,4,7},
    {5,7,7,5,5}, {5,7,7,7,5}, {7,5,5,5,7}, {7,5,7,4,4},
    {7,5,5,7,1}, {6,5,6,5,5}, {7,4,7,1,7}, {7,2,2,2,2},
    {5,5,5,5,7}, {5,5,5,5,2}, {5,5,7,7,5}, {5,5,2,5,5},
    {5,5,2,2,2}, {7,1,2,4,7},
    {7,5,5,5,7}, {2,6,2,2,7}, {6,1,2,4,7}, {6,1,2,1,6},
    {5,5,7,1,1}, {7,4,6,1,6}, {3,4,6,5,7}, {7,1,2,2,2},
    {7,5,7,5,7}, {7,5,7,1,6}
};

static void system_callback(u64 status, u64 param, void *userdata)
{
    (void)param;
    (void)userdata;

    switch (status) {
        case SYSUTIL_EXIT_GAME:
            g_exit_requested = 1;
            break;
        case SYSUTIL_MENU_OPEN:
            g_xmb_open = 1;
            break;
        case SYSUTIL_MENU_CLOSE:
            g_xmb_open = 0;
            g_redraw_requested = 1;
            break;
        default:
            break;
    }
}

static void wait_rsx_idle(gcmContextData *context)
{
    u32 label_value = 1;

    rsxSetWriteBackendLabel(context, RSX_LABEL_INDEX, label_value);
    rsxSetWaitLabel(context, RSX_LABEL_INDEX, label_value);
    rsxFlushBuffer(context);

    ++label_value;
    rsxSetWriteBackendLabel(context, RSX_LABEL_INDEX, label_value);
    rsxFlushBuffer(context);

    while (*(volatile u32 *)gcmGetLabelAddress(RSX_LABEL_INDEX) != label_value)
        usleep(30);
}

static gcmContextData *create_screen(void *host_memory, u32 host_size,
                                     u16 *screen_width, u16 *screen_height)
{
    gcmContextData *context = NULL;
    videoState state;
    videoConfiguration config;
    videoResolution resolution;

    if (rsxInit(&context, COMMAND_BUFFER_SIZE, host_size, host_memory) != 0)
        return NULL;
    if (context == NULL)
        return NULL;

    if (videoGetState(0, 0, &state) != 0 || state.state != VIDEO_STATE_ENABLED)
        goto fail;

    if (videoGetResolution(state.displayMode.resolution, &resolution) != 0)
        goto fail;

    memset(&config, 0, sizeof(config));
    config.resolution = state.displayMode.resolution;
    config.format = VIDEO_BUFFER_FORMAT_XRGB;
    config.pitch = resolution.width * sizeof(u32);
    config.aspect = state.displayMode.aspect;

    wait_rsx_idle(context);
    if (videoConfigure(0, &config, NULL, 0) != 0)
        goto fail;

    gcmSetFlipMode(GCM_FLIP_VSYNC);
    gcmResetFlipStatus();

    *screen_width = resolution.width;
    *screen_height = resolution.height;
    return context;

fail:
    rsxFinish(context, 0);
    return NULL;
}

static int create_buffer(NexBuffer *buffer, u16 width, u16 height, u32 id)
{
    u32 bytes;

    memset(buffer, 0, sizeof(*buffer));
    buffer->width = width;
    buffer->height = height;
    buffer->pitch = (u32)width * sizeof(u32);
    buffer->id = id;
    bytes = buffer->pitch * (u32)height;

    buffer->pixels = (u32 *)rsxMemalign(64, bytes);
    if (buffer->pixels == NULL)
        return 0;

    buffer->allocated = 1;
    if (rsxAddressToOffset(buffer->pixels, &buffer->offset) != 0)
        return 0;

    if (gcmSetDisplayBuffer(id, buffer->offset, buffer->pitch,
                            width, height) != 0)
        return 0;

    return 1;
}

static void wait_flip_complete(void)
{
    while (gcmGetFlipStatus() != 0)
        usleep(200);
    gcmResetFlipStatus();
}

static int flip_to(gcmContextData *context, u32 buffer_id)
{
    if (gcmSetFlip(context, buffer_id) != 0)
        return 0;

    rsxFlushBuffer(context);
    gcmSetWaitFlip(context);
    return 1;
}

static void destroy_buffer(NexBuffer *buffer)
{
    if (buffer->allocated && buffer->pixels != NULL)
        rsxFree(buffer->pixels);
    memset(buffer, 0, sizeof(*buffer));
}

static void fill_rect(NexBuffer *buffer, int x, int y, int width, int height,
                      u32 color)
{
    int row;
    int col;
    int x2;
    int y2;

    if (width <= 0 || height <= 0)
        return;

    x2 = x + width;
    y2 = y + height;

    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x2 > (int)buffer->width) x2 = (int)buffer->width;
    if (y2 > (int)buffer->height) y2 = (int)buffer->height;
    if (x >= x2 || y >= y2)
        return;

    for (row = y; row < y2; ++row) {
        u32 *line = buffer->pixels + (row * buffer->width);
        for (col = x; col < x2; ++col)
            line[col] = color;
    }
}

static void draw_border(NexBuffer *buffer, int x, int y, int width, int height,
                        int thickness, u32 color)
{
    fill_rect(buffer, x, y, width, thickness, color);
    fill_rect(buffer, x, y + height - thickness, width, thickness, color);
    fill_rect(buffer, x, y, thickness, height, color);
    fill_rect(buffer, x + width - thickness, y, thickness, height, color);
}

static u8 glyph_row(char character, int row)
{
    int index;

    if (character >= 'a' && character <= 'z')
        character = (char)(character - 'a' + 'A');

    if (character >= 'A' && character <= 'Z') {
        index = character - 'A';
        return FONT_3X5[index][row];
    }
    if (character >= '0' && character <= '9') {
        index = 26 + character - '0';
        return FONT_3X5[index][row];
    }

    switch (character) {
        case '.': return (row == 4) ? 2 : 0;
        case ':': return (row == 1 || row == 3) ? 2 : 0;
        case '-': return (row == 2) ? 7 : 0;
        case '/': return (u8)(1U << (row < 3 ? (2 - row) : 0));
        case '+': return (row == 2) ? 7 : ((row == 1 || row == 3) ? 2 : 0);
        default:  return 0;
    }
}

static void draw_text(NexBuffer *buffer, const char *text, int x, int y,
                      int scale, u32 color)
{
    int character_index;
    int row;
    int col;

    if (scale < 1)
        scale = 1;

    for (character_index = 0; text[character_index] != '\0'; ++character_index) {
        char character = text[character_index];

        if (character != ' ') {
            for (row = 0; row < 5; ++row) {
                u8 bits = glyph_row(character, row);
                for (col = 0; col < 3; ++col) {
                    if (bits & (1U << (2 - col)))
                        fill_rect(buffer, x + col * scale, y + row * scale,
                                  scale, scale, color);
                }
            }
        }
        x += 4 * scale;
    }
}

static void draw_text_centered(NexBuffer *buffer, const char *text, int center_x,
                               int y, int scale, u32 color)
{
    int text_width = (int)strlen(text) * 4 * scale - scale;
    draw_text(buffer, text, center_x - (text_width / 2), y, scale, color);
}

static void draw_logo_mark(NexBuffer *buffer, int x, int y, int size)
{
    int bar = size / 7;
    if (bar < 3) bar = 3;

    fill_rect(buffer, x, y, bar, size, COLOR_CYAN);
    fill_rect(buffer, x + bar, y + size - bar, size - (2 * bar), bar, COLOR_BLUE);
    fill_rect(buffer, x + size - bar, y, bar, size, COLOR_CYAN);
    fill_rect(buffer, x + bar, y, size - (2 * bar), bar, COLOR_BLUE);
}

static void draw_background(NexBuffer *buffer)
{
    int h = (int)buffer->height;
    int w = (int)buffer->width;

    fill_rect(buffer, 0, 0, w, h, COLOR_BG);
    fill_rect(buffer, 0, h * 3 / 4, w, h / 4, COLOR_BG_BOTTOM);
    fill_rect(buffer, 0, 0, w, 3, COLOR_BLUE);
    fill_rect(buffer, 0, h - 3, w, 3, COLOR_BLUE);

    /* Faixas discretas para dar profundidade sem pesar na renderizacao. */
    fill_rect(buffer, w / 12, h / 3, w * 10 / 12, 1, 0x00101D30);
    fill_rect(buffer, w / 12, h * 2 / 3, w * 10 / 12, 1, 0x00101D30);
}

static void draw_boot(NexBuffer *buffer, int progress)
{
    int w = (int)buffer->width;
    int h = (int)buffer->height;
    int logo_size = h / 8;
    int title_scale = w / 150;
    int bar_width = w / 3;
    int bar_height = h / 70;
    int bar_x = (w - bar_width) / 2;
    int bar_y = h * 3 / 4;

    if (title_scale < 5) title_scale = 5;
    if (title_scale > 12) title_scale = 12;
    if (logo_size < 42) logo_size = 42;
    if (bar_height < 5) bar_height = 5;

    draw_background(buffer);
    draw_logo_mark(buffer, (w - logo_size) / 2,
                   h / 5 - logo_size / 2, logo_size);

    draw_text_centered(buffer, "NEXPLAY", w / 2,
                       h / 2 - title_scale * 6, title_scale, COLOR_WHITE);
    draw_text_centered(buffer, NEXPLAY_VERSION, w / 2,
                       h / 2 + title_scale * 3, title_scale / 2 + 1,
                       COLOR_CYAN);
    draw_text_centered(buffer, "PREPARANDO INTERFACE", w / 2,
                       h * 2 / 3, (title_scale / 2) + 1, COLOR_MUTED);

    fill_rect(buffer, bar_x, bar_y, bar_width, bar_height, COLOR_TRACK);
    fill_rect(buffer, bar_x, bar_y,
              (bar_width * progress) / 100, bar_height, COLOR_CYAN);
    draw_border(buffer, bar_x, bar_y, bar_width, bar_height, 2, COLOR_BLUE);
}

static void draw_card(NexBuffer *buffer, int x, int y, int width, int height,
                      const char *label, int selected, int icon_kind,
                      int text_scale)
{
    u32 panel_color = selected ? COLOR_PANEL_SELECTED : COLOR_PANEL;
    u32 border_color = selected ? COLOR_CYAN : 0x00243B59;
    int icon_x = x + width / 10;
    int icon_y = y + height / 5;
    int icon_size = height / 5;

    fill_rect(buffer, x, y, width, height, panel_color);
    draw_border(buffer, x, y, width, height, selected ? 4 : 2, border_color);
    fill_rect(buffer, icon_x, icon_y, icon_size, icon_size, COLOR_DARK);
    draw_border(buffer, icon_x, icon_y, icon_size, icon_size, 2, COLOR_BLUE);

    if (icon_kind == 0) {
        fill_rect(buffer, icon_x + icon_size / 5, icon_y + icon_size / 2,
                  icon_size * 3 / 5, icon_size / 7, COLOR_CYAN);
        fill_rect(buffer, icon_x + icon_size / 3, icon_y + icon_size / 3,
                  icon_size / 3, icon_size / 7, COLOR_BLUE);
    } else if (icon_kind == 1) {
        fill_rect(buffer, icon_x + icon_size / 5, icon_y + icon_size / 5,
                  icon_size / 5, icon_size * 3 / 5, COLOR_CYAN);
        fill_rect(buffer, icon_x + icon_size * 2 / 5, icon_y + icon_size / 5,
                  icon_size / 5, icon_size * 3 / 5, COLOR_BLUE);
        fill_rect(buffer, icon_x + icon_size * 3 / 5, icon_y + icon_size / 5,
                  icon_size / 5, icon_size * 3 / 5, COLOR_CYAN);
    } else {
        fill_rect(buffer, icon_x + icon_size / 5, icon_y + icon_size / 4,
                  icon_size * 3 / 5, icon_size / 8, COLOR_CYAN);
        fill_rect(buffer, icon_x + icon_size / 5, icon_y + icon_size / 2,
                  icon_size * 3 / 5, icon_size / 8, COLOR_BLUE);
        fill_rect(buffer, icon_x + icon_size / 5, icon_y + icon_size * 3 / 4,
                  icon_size * 3 / 5, icon_size / 8, COLOR_CYAN);
    }

    draw_text(buffer, label, x + width / 10,
              y + height * 3 / 5, text_scale,
              selected ? COLOR_WHITE : COLOR_MUTED);

    if (selected)
        fill_rect(buffer, x + width / 10, y + height - height / 7,
                  width / 3, 3, COLOR_CYAN);
}

static void draw_menu(NexBuffer *buffer, int selected, const char *status_text)
{
    int w = (int)buffer->width;
    int h = (int)buffer->height;
    int margin = w / 14;
    int gap = w / 45;
    int card_y = h * 2 / 5;
    int card_height = h / 3;
    int card_width = (w - (2 * margin) - (2 * gap)) / 3;
    int title_scale = w / 150;
    int card_scale = w / 250;
    int small_scale = w / 500;
    int i;
    const char *labels[MENU_ITEMS] = {
        "CLOUD GAMING", "BIBLIOTECA", "AJUSTES"
    };

    if (title_scale < 5) title_scale = 5;
    if (title_scale > 12) title_scale = 12;
    if (card_scale < 2) card_scale = 2;
    if (card_scale > 6) card_scale = 6;
    if (small_scale < 2) small_scale = 2;
    if (small_scale > 4) small_scale = 4;

    draw_background(buffer);
    draw_logo_mark(buffer, margin, h / 10, h / 12);
    draw_text(buffer, "NEXPLAY", margin + h / 10, h / 10 + 2,
              title_scale, COLOR_WHITE);
    draw_text(buffer, "V0.02  /  PS3 EDITION", margin + h / 10,
              h / 10 + title_scale * 6, small_scale, COLOR_CYAN);

    fill_rect(buffer, margin, h / 4, w - 2 * margin, 2, 0x00243B59);
    draw_text(buffer, "SEU HUB DE JOGOS", margin, h / 4 + h / 18,
              small_scale + 1, COLOR_MUTED);

    for (i = 0; i < MENU_ITEMS; ++i) {
        int x = margin + i * (card_width + gap);
        draw_card(buffer, x, card_y, card_width, card_height,
                  labels[i], i == selected, i, card_scale);
    }

    draw_text(buffer, status_text, margin, h * 4 / 5,
              small_scale, COLOR_CYAN);
    draw_text(buffer, "D-PAD NAVEGAR   X ABRIR   START SAIR",
              margin, h * 9 / 10, small_scale, COLOR_MUTED);
}

static void render_both(gcmContextData *context, NexBuffer buffers[FRAMEBUFFER_COUNT],
                        int *front_buffer, int boot_screen, int progress,
                        int selected, const char *status_text)
{
    int back_buffer = 1 - *front_buffer;

    /* Desenha primeiro no buffer que nao esta sendo exibido. */
    wait_flip_complete();
    if (boot_screen)
        draw_boot(&buffers[back_buffer], progress);
    else
        draw_menu(&buffers[back_buffer], selected, status_text);

    if (!flip_to(context, (u32)back_buffer))
        return;

    *front_buffer = back_buffer;

    /* Agora o antigo buffer frontal esta livre e recebe a mesma imagem. */
    wait_flip_complete();
    if (boot_screen)
        draw_boot(&buffers[1 - *front_buffer], progress);
    else
        draw_menu(&buffers[1 - *front_buffer], selected, status_text);
}

static int poll_controller(int *selected, char *status_text, size_t status_size)
{
    padInfo info;
    padData data;
    int changed = 0;

    memset(&info, 0, sizeof(info));
    memset(&data, 0, sizeof(data));

    if (ioPadGetInfo(&info) != 0 || !info.status[0])
        return 0;
    if (ioPadGetData(0, &data) != 0 || data.len == 0)
        return 0;

    if (data.BTN_LEFT || data.BTN_UP) {
        *selected = (*selected + MENU_ITEMS - 1) % MENU_ITEMS;
        snprintf(status_text, status_size, "STATUS: PRONTO");
        changed = 1;
    }
    if (data.BTN_RIGHT || data.BTN_DOWN) {
        *selected = (*selected + 1) % MENU_ITEMS;
        snprintf(status_text, status_size, "STATUS: PRONTO");
        changed = 1;
    }

    if (data.BTN_CROSS) {
        if (*selected == 0)
            snprintf(status_text, status_size, "CLOUD GAMING: EM PREPARACAO");
        else if (*selected == 1)
            snprintf(status_text, status_size, "BIBLIOTECA: EM PREPARACAO");
        else
            snprintf(status_text, status_size, "AJUSTES: EM PREPARACAO");
        changed = 1;
    }

    if (data.BTN_CIRCLE) {
        snprintf(status_text, status_size, "STATUS: PRONTO");
        changed = 1;
    }

    if (data.BTN_START)
        g_exit_requested = 1;

    return changed;
}

int main(void)
{
    void *host_memory = NULL;
    gcmContextData *context = NULL;
    NexBuffer buffers[FRAMEBUFFER_COUNT];
    u16 screen_width = 0;
    u16 screen_height = 0;
    int pad_initialized = 0;
    int callback_registered = 0;
    int front_buffer = 0;
    int flip_started = 0;
    int boot_frame = 0;
    int booting = 1;
    int selected = 0;
    int result = 0;
    char status_text[64] = "STATUS: PRONTO";

    memset(buffers, 0, sizeof(buffers));

    host_memory = memalign(1024 * 1024, HOST_SIZE);
    if (host_memory == NULL) {
        result = 1;
        goto cleanup;
    }

    context = create_screen(host_memory, HOST_SIZE,
                            &screen_width, &screen_height);
    if (context == NULL) {
        result = 2;
        goto cleanup;
    }

    if (!create_buffer(&buffers[0], screen_width, screen_height, 0) ||
        !create_buffer(&buffers[1], screen_width, screen_height, 1)) {
        result = 3;
        goto cleanup;
    }
    if (ioPadInit(7) != 0) {
        result = 4;
        goto cleanup;
    }
    pad_initialized = 1;

    if (sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT0,
                                system_callback, NULL) != 0) {
        result = 5;
        goto cleanup;
    }
    callback_registered = 1;

    draw_boot(&buffers[0], 0);
    draw_boot(&buffers[1], 0);
    if (!flip_to(context, 0)) {
        result = 6;
        goto cleanup;
    }
    front_buffer = 0;
    flip_started = 1;

    while (!g_exit_requested) {
        sysUtilCheckCallback();
        if (g_exit_requested)
            break;

        /* O XMB tem prioridade: nao redesenha por cima do menu do sistema. */
        if (g_xmb_open) {
            usleep(10000);
            continue;
        }

        if (booting) {
            ++boot_frame;
            if (boot_frame >= BOOT_FRAMES) {
                booting = 0;
                render_both(context, buffers, &front_buffer, 0, 100,
                            selected, status_text);
            } else if ((boot_frame % 6) == 0) {
                int progress = (boot_frame * 100) / BOOT_FRAMES;
                render_both(context, buffers, &front_buffer, 1, progress,
                            selected, status_text);
            }
        } else {
            int changed = poll_controller(&selected, status_text,
                                          sizeof(status_text));
            if (g_redraw_requested) {
                g_redraw_requested = 0;
                changed = 1;
            }
            if (changed) {
                render_both(context, buffers, &front_buffer, 0, 100,
                            selected, status_text);
            }
        }

        usleep(16667);
    }

cleanup:
    if (callback_registered)
        sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);

    if (pad_initialized)
        ioPadEnd();

    if (context != NULL) {
        if (flip_started)
            gcmSetWaitFlip(context);
        destroy_buffer(&buffers[0]);
        destroy_buffer(&buffers[1]);
        rsxFinish(context, 1);
    }

    if (host_memory != NULL)
        free(host_memory);

    return result;
}
