
/*
 * NEXPLAY v0.03
 * PS3 Homebrew - PSL1GHT
 *
 * Interface inspirada no DeepPlay 00.07 e PS5.
 * Base RSX preservada do NexPlay v0.02.
 *
 * Servicos:
 * - Xbox Cloud Gaming
 * - NVIDIA GeForce NOW
 * - YouTube
 *
 * Plataformas: PS3 HEN / CFW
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

#define VERSION "V0.03"
#define HOST_SIZE (1024 * 1024)
#define COMMAND_BUFFER_SIZE (1024 * 1024)
#define FRAMEBUFFER_COUNT 2
#define BOOT_FRAMES 180
#define RSX_LABEL_INDEX 255

#define BG          0x00070D19
#define BG_BOTTOM   0x00040A14
#define PANEL       0x00101D31
#define SELECTED    0x00152E4D
#define BLUE        0x003B82F6
#define CYAN        0x0046D9FF
#define WHITE       0x00F3F7FF
#define MUTED       0x008CA6C7
#define DARK        0x00050B15
#define LINE        0x00243B59

#define HOME_ITEMS 4

typedef struct {
    u32 *pixels;
    u32 width;
    u32 height;
    u32 pitch;
    u32 offset;
    u32 id;
    int allocated;
} NexBuffer;

typedef enum {
    PAGE_SPLASH,
    PAGE_PROFILE,
    PAGE_WELCOME,
    PAGE_HOME,
    PAGE_LIBRARY,
    PAGE_COLLECTIONS,
    PAGE_XBOX,
    PAGE_GEFORCE,
    PAGE_YOUTUBE,
    PAGE_SETTINGS,
    PAGE_CONTROL
} NexPage;

typedef struct {
    NexPage page;
    NexPage previous_page;
    int selected;
    int tab;
    int profile;
    int sound;
    int animations;
    int fps_priority;
} NexState;

static NexState app;

static volatile int exit_requested = 0;
static volatile int xmb_open = 0;
static volatile int redraw_requested = 0;

/* =====================================================
   FONTE
   ===================================================== */

static const u8 FONT_3X5[36][5] = {
    {7,5,7,5,5},{6,5,6,5,6},{7,4,4,4,7},
    {6,5,5,5,6},{7,4,6,4,7},{7,4,6,4,4},
    {7,4,5,5,7},{5,5,7,5,5},{7,2,2,2,7},
    {1,1,1,5,7},{5,5,6,5,5},{4,4,4,4,7},
    {5,7,7,5,5},{5,7,7,7,5},{7,5,5,5,7},
    {7,5,7,4,4},{7,5,5,7,1},{6,5,6,5,5},
    {7,4,7,1,7},{7,2,2,2,2},{5,5,5,5,7},
    {5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},
    {5,5,2,2,2},{7,1,2,4,7},
    {7,5,5,5,7},{2,6,2,2,7},{6,1,2,4,7},
    {6,1,2,1,6},{5,5,7,1,1},{7,4,6,1,6},
    {3,4,6,5,7},{7,1,2,2,2},{7,5,7,5,7},
    {7,5,7,1,6}
};

/* =====================================================
   SISTEMA
   ===================================================== */

static void system_callback(u64 status, u64 param, void *userdata)
{
    (void)param;
    (void)userdata;

    switch (status) {
        case SYSUTIL_EXIT_GAME:
            exit_requested = 1;
            break;

        case SYSUTIL_MENU_OPEN:
            xmb_open = 1;
            break;

        case SYSUTIL_MENU_CLOSE:
            xmb_open = 0;
            redraw_requested = 1;
            break;

        default:
            break;
    }
}

/* =====================================================
   RSX - INICIALIZACAO DO V0.02
   ===================================================== */

static void wait_rsx_idle(gcmContextData *context)
{
    u32 label_value = 1;

    rsxSetWriteBackendLabel(context, RSX_LABEL_INDEX, label_value);
    rsxSetWaitLabel(context, RSX_LABEL_INDEX, label_value);
    rsxFlushBuffer(context);

    ++label_value;

    rsxSetWriteBackendLabel(context, RSX_LABEL_INDEX, label_value);
    rsxFlushBuffer(context);

    while (*(volatile u32 *)gcmGetLabelAddress(RSX_LABEL_INDEX)
           != label_value) {
        usleep(30);
    }
}

static gcmContextData *create_screen(
    void *host_memory,
    u32 host_size,
    u16 *screen_width,
    u16 *screen_height)
{
    gcmContextData *context = NULL;
    videoState state;
    videoConfiguration config;
    videoResolution resolution;

    if (rsxInit(&context, COMMAND_BUFFER_SIZE,
                host_size, host_memory) != 0) {
        return NULL;
    }

    if (context == NULL)
        return NULL;

    if (videoGetState(0, 0, &state) != 0 ||
        state.state != VIDEO_STATE_ENABLED) {
        goto fail;
    }

    if (videoGetResolution(state.displayMode.resolution,
                           &resolution) != 0) {
        goto fail;
    }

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

static int create_buffer(
    NexBuffer *buffer,
    u16 width,
    u16 height,
    u32 id)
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

    if (rsxAddressToOffset(buffer->pixels,
                          &buffer->offset) != 0) {
        return 0;
    }

    if (gcmSetDisplayBuffer(
            id,
            buffer->offset,
            buffer->pitch,
            width,
            height) != 0) {
        return 0;
    }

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

/* =====================================================
   DESENHO
   ===================================================== */

static void rect(
    NexBuffer *b,
    int x,
    int y,
    int w,
    int h,
    u32 color)
{
    int row;
    int col;
    int x2;
    int y2;

    if (w <= 0 || h <= 0)
        return;

    x2 = x + w;
    y2 = y + h;

    if (x < 0) x = 0;
    if (y < 0) y = 0;

    if (x2 > (int)b->width)
        x2 = (int)b->width;

    if (y2 > (int)b->height)
        y2 = (int)b->height;

    if (x >= x2 || y >= y2)
        return;

    for (row = y; row < y2; ++row) {
        u32 *line = b->pixels + row * b->width;

        for (col = x; col < x2; ++col)
            line[col] = color;
    }
}

static void border(
    NexBuffer *b,
    int x,
    int y,
    int w,
    int h,
    int thickness,
    u32 color)
{
    rect(b, x, y, w, thickness, color);
    rect(b, x, y + h - thickness, w, thickness, color);
    rect(b, x, y, thickness, h, color);
    rect(b, x + w - thickness, y, thickness, h, color);
}

static u8 glyph(char c, int row)
{
    int index;

    if (c >= 'a' && c <= 'z')
        c = (char)(c - 'a' + 'A');

    if (c >= 'A' && c <= 'Z') {
        index = c - 'A';
        return FONT_3X5[index][row];
    }

    if (c >= '0' && c <= '9') {
        index = 26 + c - '0';
        return FONT_3X5[index][row];
    }

    switch (c) {
        case '.': return row == 4 ? 2 : 0;
        case ':': return (row == 1 || row == 3) ? 2 : 0;
        case '-': return row == 2 ? 7 : 0;
        case '/': return (u8)(1U << (row < 3 ? 2-row : 0));
        case '+': return row == 2 ? 7 :
                         ((row == 1 || row == 3) ? 2 : 0);
        default: return 0;
    }
}

static void text(
    NexBuffer *b,
    const char *str,
    int x,
    int y,
    int scale,
    u32 color)
{
    int i, row, col;

    if (scale < 1)
        scale = 1;

    for (i = 0; str[i] != '\0'; ++i) {
        for (row = 0; row < 5; ++row) {
            u8 bits = glyph(str[i], row);

            for (col = 0; col < 3; ++col) {
                if (bits & (1U << (2-col))) {
                    rect(b,
                        x + col * scale,
                        y + row * scale,
                        scale,
                        scale,
                        color);
                }
            }
        }

        x += 4 * scale;
    }
}

static void centered(
    NexBuffer *b,
    const char *str,
    int center_x,
    int y,
    int scale,
    u32 color)
{
    int width = (int)strlen(str) * 4 * scale - scale;

    text(b, str, center_x - width / 2, y, scale, color);
}

static void background(NexBuffer *b)
{
    int w = b->width;
    int h = b->height;

    rect(b, 0, 0, w, h, BG);
    rect(b, 0, h * 3 / 4, w, h / 4, BG_BOTTOM);

    rect(b, 0, 0, w, 3, BLUE);
    rect(b, 0, h - 3, w, 3, BLUE);

    rect(b, w/12, h/3, w*10/12, 1, LINE);
    rect(b, w/12, h*2/3, w*10/12, 1, LINE);
}

static void logo(NexBuffer *b, int x, int y, int size)
{
    int bar = size / 7;

    if (bar < 3)
        bar = 3;

    rect(b, x, y, bar, size, CYAN);
    rect(b, x + bar, y + size - bar,
         size - 2*bar, bar, BLUE);
    rect(b, x + size - bar, y, bar, size, CYAN);
    rect(b, x + bar, y,
         size - 2*bar, bar, BLUE);
}

static void header(NexBuffer *b, const char *subtitle)
{
    int w = b->width;
    int h = b->height;
    int scale = w / 300;

    if (scale < 3) scale = 3;
    if (scale > 5) scale = 5;

    logo(b, w/14, h/12, h/14);

    text(b, "NEXPLAY", w/14 + h/11,
         h/12 + 2, scale, WHITE);

    text(b, VERSION, w/14 + h/11,
         h/12 + scale*6, 2, CYAN);

    text(b, subtitle, w/14, h/4,
         scale, MUTED);

    rect(b, w/14, h/3, w*6/7, 2, LINE);
}

static void card(
    NexBuffer *b,
    int x,
    int y,
    int w,
    int h,
    const char *label,
    int selected,
    int icon)
{
    int ix = x + w/10;
    int iy = y + h/5;
    int is = h/5;

    rect(b, x, y, w, h, selected ? SELECTED : PANEL);

    border(b, x, y, w, h,
           selected ? 4 : 2,
           selected ? CYAN : LINE);

    rect(b, ix, iy, is, is, DARK);
    border(b, ix, iy, is, is, 2, BLUE);

    if (icon == 0) {
        rect(b, ix + is/5, iy + is/2,
             is*3/5, is/7, CYAN);
    } else if (icon == 1) {
        rect(b, ix + is/5, iy + is/5,
             is/5, is*3/5, CYAN);
        rect(b, ix + is*2/5, iy + is/5,
             is/5, is*3/5, BLUE);
        rect(b, ix + is*3/5, iy + is/5,
             is/5, is*3/5, CYAN);
    } else {
        rect(b, ix + is/5, iy + is/4,
             is*3/5, is/8, CYAN);
        rect(b, ix + is/5, iy + is/2,
             is*3/5, is/8, BLUE);
        rect(b, ix + is/5, iy + is*3/4,
             is*3/5, is/8, CYAN);
    }

    text(b, label, x + w/10,
         y + h*3/5, 3,
         selected ? WHITE : MUTED);

    if (selected)
        rect(b, x + w/10, y + h - h/7,
             w/3, 3, CYAN);
}

/* =====================================================
   SPLASH
   ===================================================== */

static void draw_splash(NexBuffer *b, int progress)
{
    int w = b->width;
    int h = b->height;
    int size = h/8;
    int scale = w/150;
    int barw = w/3;
    int barh = h/70;

    if (scale < 5) scale = 5;
    if (scale > 12) scale = 12;
    if (barh < 5) barh = 5;

    background(b);

    logo(b, w/2-size/2, h/5, size);

    centered(b, "NEXPLAY", w/2,
             h/2, scale, WHITE);

    centered(b, VERSION, w/2,
             h/2 + scale*9, 4, CYAN);

    centered(b, "PREPARANDO INTERFACE",
             w/2, h*2/3, 3, MUTED);

    rect(b, w/3, h*3/4, barw, barh, LINE);
    rect(b, w/3, h*3/4,
         barw*progress/100, barh, CYAN);

    border(b, w/3, h*3/4,
           barw, barh, 2, BLUE);
}

/* =====================================================
   HOME
   ===================================================== */

static const char *games[] = {
    "XBOX CLOUD",
    "GEFORCE NOW",
    "BIBLIOTECA",
    "COLECOES"
};

static const char *media[] = {
    "YOUTUBE",
    "BIBLIOTECA",
    "COLECOES",
    "AJUSTES"
};

static void draw_home(NexBuffer *b)
{
    int w = b->width;
    int h = b->height;
    int margin = w/14;
    int gap = w/45;
    int cardw = (w - 2*margin - 3*gap)/4;
    int cardh = h/3;
    int y = h*2/5;
    int scale = w/350;
    int i;
    const char **items;

    if (scale < 3)
        scale = 3;

    background(b);
    header(b, "SEU HUB DE JOGOS");

    text(b, "JOGOS", margin, h/2-h/16,
         scale, app.tab == 0 ? CYAN : MUTED);

    text(b, "MIDIA", margin+w/8, h/2-h/16,
         scale, app.tab == 1 ? CYAN : MUTED);

    items = app.tab == 0 ? games : media;

    for (i = 0; i < HOME_ITEMS; ++i) {
        int x = margin + i*(cardw+gap);

        card(b, x, y, cardw, cardh,
             items[i], i == app.selected, i % 3);
    }

    text(b, "PERFIL PRINCIPAL",
         margin, h*4/5, 3, CYAN);

    text(b, "D-PAD NAVEGAR   X ABRIR",
         margin, h*9/10, 3, MUTED);

    text(b, "O VOLTAR   TRIANGULO MENU",
         w/2, h*9/10, 3, MUTED);
}

/* =====================================================
   TELAS INTERNAS
   ===================================================== */

static void draw_page(
    NexBuffer *b,
    const char *title,
    const char *first,
    const char *second,
    const char *description)
{
    int w = b->width;
    int h = b->height;
    int margin = w/12;

    background(b);
    header(b, title);

    card(b, margin, h/2-h/9,
         w*3/4, h/5,
         first, app.selected == 0, 0);

    card(b, margin, h/2+h/10,
         w*3/4, h/5,
         second, app.selected == 1, 1);

    text(b, description,
         margin, h*4/5, 3, CYAN);

    text(b, "X CONFIRMAR   O VOLTAR",
         margin, h*9/10, 3, MUTED);
}

static void draw_control(NexBuffer *b)
{
    background(b);
    header(b, "CONTROL CENTER");

    card(b, b->width/10, b->height/2,
         b->width*4/5, b->height/7,
         "SOM", app.selected == 0, 0);

    card(b, b->width/10, b->height*2/3,
         b->width*4/5, b->height/7,
         "CONFIGURACOES", app.selected == 1, 1);

    text(b, "O FECHAR",
         b->width/10, b->height*9/10,
         3, MUTED);
}

static void render_page(NexBuffer *b, int progress)
{
    switch (app.page) {
        case PAGE_SPLASH:
            draw_splash(b, progress);
            break;

        case PAGE_PROFILE:
            draw_page(b, "ESCOLHA SEU PERFIL",
                      "PERFIL PRINCIPAL",
                      "CONVIDADO",
                      "X SELECIONAR PERFIL");
            break;

        case PAGE_WELCOME:
            draw_page(b, "BEM VINDO AO NEXPLAY",
                      "COMECAR",
                      "VOLTAR",
                      "SEU HUB DE ENTRETENIMENTO");
            break;

        case PAGE_HOME:
            draw_home(b);
            break;

        case PAGE_LIBRARY:
            draw_page(b, "BIBLIOTECA",
                      "MEUS JOGOS",
                      "VOLTAR PARA HOME",
                      "SUA COLECAO");
            break;

        case PAGE_COLLECTIONS:
            draw_page(b, "COLECOES",
                      "FAVORITOS",
                      "TODOS OS JOGOS",
                      "ORGANIZE SUA BIBLIOTECA");
            break;

        case PAGE_XBOX:
            draw_page(b, "XBOX CLOUD GAMING",
                      "ABRIR XBOX CLOUD",
                      "VOLTAR PARA HOME",
                      "ACESSO PELO NAVEGADOR");
            break;

        case PAGE_GEFORCE:
            draw_page(b, "GEFORCE NOW",
                      "ABRIR GEFORCE NOW",
                      "VOLTAR PARA HOME",
                      "ACESSO PELO NAVEGADOR");
            break;

        case PAGE_YOUTUBE:
            draw_page(b, "YOUTUBE",
                      "ABRIR YOUTUBE",
                      "VOLTAR PARA MIDIA",
                      "VIDEO E ENTRETENIMENTO");
            break;

        case PAGE_SETTINGS:
            draw_page(b, "CONFIGURACOES",
                      app.sound ? "SOM LIGADO" : "SOM DESLIGADO",
                      app.animations ? "ANIMACOES LIGADAS" :
                                       "ANIMACOES DESLIGADAS",
                      app.fps_priority ?
                      "PRIORIDADE DE DESEMPENHO ATIVA" :
                      "PRIORIDADE DE DESEMPENHO DESATIVADA");
            break;

        case PAGE_CONTROL:
            draw_control(b);
            break;

        default:
            draw_home(b);
            break;
    }
}

/* =====================================================
   DOUBLE BUFFER
   ===================================================== */

static void render_both(
    gcmContextData *context,
    NexBuffer buffers[FRAMEBUFFER_COUNT],
    int *front,
    int progress)
{
    int back = 1 - *front;

    wait_flip_complete();

    render_page(&buffers[back], progress);

    if (!flip_to(context, (u32)back))
        return;

    *front = back;

    wait_flip_complete();

    render_page(&buffers[1-*front], progress);
}

/* =====================================================
   NAVEGACAO
   ===================================================== */

static void home(void)
{
    app.page = PAGE_HOME;
    app.selected = 0;
}

static void open_selected(void)
{
    if (app.page == PAGE_PROFILE) {
        app.profile = app.selected;
        app.page = PAGE_WELCOME;
        app.selected = 0;
        return;
    }

    if (app.page == PAGE_WELCOME) {
        home();
        return;
    }

    if (app.page == PAGE_HOME) {
        if (app.tab == 0) {
            switch (app.selected) {
                case 0: app.page = PAGE_XBOX; break;
                case 1: app.page = PAGE_GEFORCE; break;
                case 2: app.page = PAGE_LIBRARY; break;
                case 3: app.page = PAGE_COLLECTIONS; break;
            }
        } else {
            switch (app.selected) {
                case 0: app.page = PAGE_YOUTUBE; break;
                case 1: app.page = PAGE_LIBRARY; break;
                case 2: app.page = PAGE_COLLECTIONS; break;
                case 3: app.page = PAGE_SETTINGS; break;
            }
        }

        app.selected = 0;
        return;
    }

    if (app.page == PAGE_CONTROL) {
        if (app.selected == 1)
            app.page = PAGE_SETTINGS;
        else
            app.sound = !app.sound;

        app.selected = 0;
        return;
    }

    if (app.page == PAGE_SETTINGS) {
        if (app.selected == 0)
            app.sound = !app.sound;
        else if (app.selected == 1)
            app.animations = !app.animations;
        else
            app.fps_priority = !app.fps_priority;

        return;
    }

    if (app.page == PAGE_XBOX ||
        app.page == PAGE_GEFORCE ||
        app.page == PAGE_YOUTUBE) {
        /* Abertura externa ainda nao integrada. */
        return;
    }

    home();
}

static void go_back(void)
{
    if (app.page == PAGE_CONTROL) {
        home();
        return;
    }

    if (app.page == PAGE_PROFILE ||
        app.page == PAGE_WELCOME) {
        home();
        return;
    }

    if (app.page != PAGE_HOME)
        home();
    else
        app.tab = 0;

    app.selected = 0;
}

static int poll_controller(void)
{
    padInfo info;
    padData data;

    memset(&info, 0, sizeof(info));
    memset(&data, 0, sizeof(data));

    if (ioPadGetInfo(&info) != 0 || !info.status[0])
        return 0;

    if (ioPadGetData(0, &data) != 0 || data.len == 0)
        return 0;

    if (data.BTN_LEFT) {
        if (app.page == PAGE_HOME)
            app.selected = (app.selected + 3) % 4;
        else
            app.selected = (app.selected == 0) ? 1 : 0;

        return 1;
    }

    if (data.BTN_RIGHT) {
        if (app.page == PAGE_HOME)
            app.selected = (app.selected + 1) % 4;
        else
            app.selected = (app.selected == 0) ? 1 : 0;

        return 1;
    }

    if (data.BTN_UP) {
        if (app.page == PAGE_HOME) {
            app.tab = 0;
            app.selected = 0;
        } else {
            app.selected = 0;
        }

        return 1;
    }

    if (data.BTN_DOWN) {
        if (app.page == PAGE_HOME) {
            app.tab = 1;
            app.selected = 0;
        } else {
            app.selected = 1;
        }

        return 1;
    }

    if (data.BTN_CROSS) {
        open_selected();
        return 1;
    }

    if (data.BTN_CIRCLE) {
        go_back();
        return 1;
    }

    if (data.BTN_TRIANGLE) {
        if (app.page != PAGE_CONTROL) {
            app.previous_page = app.page;
            app.page = PAGE_CONTROL;
            app.selected = 0;
        } else {
            app.page = app.previous_page;
        }

        return 1;
    }

    if (data.BTN_START) {
        exit_requested = 1;
        return 1;
    }

    return 0;
}

/* =====================================================
   MAIN
   ===================================================== */

int main(void)
{
    void *host_memory = NULL;
    gcmContextData *context = NULL;

    NexBuffer buffers[FRAMEBUFFER_COUNT];

    u16 screen_width = 0;
    u16 screen_height = 0;

    int pad_initialized = 0;
    int callback_registered = 0;
    int front = 0;
    int flip_started = 0;
    int boot_frame = 0;
    int result = 0;

    memset(buffers, 0, sizeof(buffers));
    memset(&app, 0, sizeof(app));

    app.page = PAGE_SPLASH;
    app.previous_page = PAGE_HOME;
    app.tab = 0;
    app.profile = 0;
    app.sound = 1;
    app.animations = 1;
    app.fps_priority = 1;

    host_memory = memalign(1024 * 1024, HOST_SIZE);

    if (host_memory == NULL) {
        result = 1;
        goto cleanup;
    }

    context = create_screen(
        host_memory,
        HOST_SIZE,
        &screen_width,
        &screen_height
    );

    if (context == NULL) {
        result = 2;
        goto cleanup;
    }

    if (!create_buffer(&buffers[0],
                       screen_width, screen_height, 0) ||
        !create_buffer(&buffers[1],
                       screen_width, screen_height, 1)) {
        result = 3;
        goto cleanup;
    }

    if (ioPadInit(7) != 0) {
        result = 4;
        goto cleanup;
    }

    pad_initialized = 1;

    if (sysUtilRegisterCallback(
            SYSUTIL_EVENT_SLOT0,
            system_callback,
            NULL) != 0) {
        result = 5;
        goto cleanup;
    }

    callback_registered = 1;

    draw_splash(&buffers[0], 0);
    draw_splash(&buffers[1], 0);

    if (!flip_to(context, 0)) {
        result = 6;
        goto cleanup;
    }

    front = 0;
    flip_started = 1;

    while (!exit_requested) {
        int changed = 0;

        sysUtilCheckCallback();

        if (exit_requested)
            break;

        if (xmb_open) {
            usleep(10000);
            continue;
        }

        if (app.page == PAGE_SPLASH) {
            ++boot_frame;

            if (boot_frame >= BOOT_FRAMES) {
                app.page = PAGE_PROFILE;
                app.selected = 0;
                changed = 1;
            } else if ((boot_frame % 6) == 0) {
                int progress = boot_frame * 100 / BOOT_FRAMES;

                render_both(context, buffers,
                            &front, progress);
            }
        } else {
            changed = poll_controller();

            if (redraw_requested) {
                redraw_requested = 0;
                changed = 1;
            }

            if (changed) {
                render_both(context, buffers,
                            &front, 100);
            }
        }

        if (changed && app.page != PAGE_SPLASH) {
            render_both(context, buffers, &front, 100);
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
