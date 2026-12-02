/*
 * NEXPLAY v0.03
 * PS3 Homebrew - PSL1GHT
 *
 * Base RSX preservada do NexPlay v0.02.
 * Mudancas da v0.03:
 *  - Entrada com deteccao de clique (sem repeticao descontrolada)
 *    e repeticao controlada no D-PAD.
 *  - Controle de flip corrigido (sem espera infinita).
 *  - Um unico redesenho por mudanca (antes eram quatro).
 *  - Layout da home corrigido (abas nao cobrem mais os cards).
 *  - START abre opcoes, SELECT liga/desliga ajuda, L1/R1 trocam abas.
 *  - Servicos de nuvem mostram "nao disponivel": ainda nao existem.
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

/* Botoes (mascara) */
#define K_UP        0x0001
#define K_DOWN      0x0002
#define K_LEFT      0x0004
#define K_RIGHT     0x0008
#define K_CROSS     0x0010
#define K_CIRCLE    0x0020
#define K_TRIANGLE  0x0040
#define K_START     0x0080
#define K_SELECT    0x0100
#define K_L1        0x0200
#define K_R1        0x0400
#define K_DPAD      (K_UP | K_DOWN | K_LEFT | K_RIGHT)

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
    int previous_selected;
    int selected;
    int tab;
    int focus_tabs;
    int profile;
    int sound;
    int animations;
    int fps_priority;
    int show_help;
} NexState;

static NexState app;

static volatile int exit_requested = 0;
static volatile int xmb_open = 0;
static volatile int redraw_requested = 0;

static int flip_pending = 0;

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
   RSX - INICIALIZACAO DO V0.02 (PRESERVADA)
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

/*
 * Espera so se existe um flip pendente.
 * (No v0.03 original esta espera ficava presa quando
 * nao havia flip pendente.)
 */
static void wait_flip_complete(void)
{
    if (!flip_pending)
        return;

    while (gcmGetFlipStatus() != 0)
        usleep(200);

    gcmResetFlipStatus();
    flip_pending = 0;
}

static int flip_to(gcmContextData *context, u32 buffer_id)
{
    if (gcmSetFlip(context, buffer_id) != 0)
        return 0;

    rsxFlushBuffer(context);
    gcmSetWaitFlip(context);

    flip_pending = 1;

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

/* Escala de texto padrao conforme a resolucao */
static int ui_scale(NexBuffer *b)
{
    int s = (int)b->width / 280;

    if (s < 3) s = 3;
    if (s > 6) s = 6;

    return s;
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

/* Linha de lista (telas internas) */
static void row_item(
    NexBuffer *b,
    int x,
    int y,
    int w,
    int h,
    const char *label,
    int selected,
    int scale)
{
    rect(b, x, y, w, h, selected ? SELECTED : PANEL);

    border(b, x, y, w, h,
           selected ? 4 : 2,
           selected ? CYAN : LINE);

    if (selected)
        rect(b, x + 8, y + h/4, 6, h/2, CYAN);

    text(b, label, x + w/30 + 12,
         y + (h - 5 * scale) / 2, scale,
         selected ? WHITE : MUTED);
}

static void draw_help(NexBuffer *b)
{
    int s = ui_scale(b) - 1;

    if (s < 2)
        s = 2;

    if (!app.show_help)
        return;

    text(b, "X OK  O VOLTAR  START OPCOES  SELECT AJUDA",
         b->width / 12, b->height * 9 / 10, s, MUTED);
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
    int cardh = h*3/10;
    int cy = h*46/100;
    int ty = h*36/100;
    int s = ui_scale(b);
    int tab_w = 6 * 4 * s;
    int i;
    const char **items;

    background(b);
    header(b, "SEU HUB DE JOGOS");

    /* Abas */
    text(b, "JOGOS", margin, ty, s,
         app.tab == 0 ? WHITE : MUTED);
    text(b, "MIDIA", margin + w/8, ty, s,
         app.tab == 1 ? WHITE : MUTED);

    rect(b, margin + (app.tab == 0 ? 0 : w/8),
         ty + 5*s + 6, tab_w,
         app.focus_tabs ? 5 : 3, CYAN);

    items = app.tab == 0 ? games : media;

    for (i = 0; i < HOME_ITEMS; ++i) {
        int x = margin + i*(cardw+gap);

        card(b, x, cy, cardw, cardh,
             items[i],
             (!app.focus_tabs && i == app.selected),
             i % 3);
    }

    text(b, app.profile == 0 ? "PERFIL: PRINCIPAL"
                             : "PERFIL: CONVIDADO",
         margin, h*80/100, 3, CYAN);

    draw_help(b);
}

/* =====================================================
   TELAS INTERNAS
   ===================================================== */

static void draw_list(
    NexBuffer *b,
    const char *title,
    const char *const *labels,
    int count,
    const char *note)
{
    int w = b->width;
    int h = b->height;
    int margin = w/12;
    int ih = h/12;
    int gap = h/60;
    int y0 = h*38/100;
    int s = ui_scale(b);
    int i;

    background(b);
    header(b, title);

    for (i = 0; i < count; ++i) {
        row_item(b, margin, y0 + i*(ih+gap),
                 w - 2*margin, ih,
                 labels[i], i == app.selected, s);
    }

    text(b, note, margin, h*82/100, s, CYAN);

    draw_help(b);
}

static int item_count(void)
{
    switch (app.page) {
        case PAGE_SETTINGS: return 4;
        case PAGE_CONTROL:  return 3;
        case PAGE_HOME:     return HOME_ITEMS;
        default:            return 2;
    }
}

static void render_page(NexBuffer *b, int progress)
{
    static const char *const profile_items[] = {
        "PERFIL PRINCIPAL", "CONVIDADO"
    };
    static const char *const welcome_items[] = {
        "COMECAR", "VOLTAR"
    };
    static const char *const library_items[] = {
        "MEUS JOGOS", "VOLTAR PARA HOME"
    };
    static const char *const collection_items[] = {
        "FAVORITOS", "VOLTAR PARA HOME"
    };
    static const char *const xbox_items[] = {
        "XBOX CLOUD GAMING - EM BREVE", "VOLTAR PARA HOME"
    };
    static const char *const geforce_items[] = {
        "GEFORCE NOW - EM BREVE", "VOLTAR PARA HOME"
    };
    static const char *const youtube_items[] = {
        "YOUTUBE - EM BREVE", "VOLTAR PARA HOME"
    };

    const char *labels[4];

    switch (app.page) {
        case PAGE_SPLASH:
            draw_splash(b, progress);
            break;

        case PAGE_PROFILE:
            draw_list(b, "ESCOLHA SEU PERFIL",
                      profile_items, 2,
                      "X SELECIONAR PERFIL");
            break;

        case PAGE_WELCOME:
            draw_list(b, "BEM VINDO AO NEXPLAY",
                      welcome_items, 2,
                      "SEU HUB DE ENTRETENIMENTO");
            break;

        case PAGE_HOME:
            draw_home(b);
            break;

        case PAGE_LIBRARY:
            draw_list(b, "BIBLIOTECA",
                      library_items, 2,
                      "AINDA SEM JOGOS NESTA VERSAO");
            break;

        case PAGE_COLLECTIONS:
            draw_list(b, "COLECOES",
                      collection_items, 2,
                      "AINDA SEM COLECOES NESTA VERSAO");
            break;

        case PAGE_XBOX:
            draw_list(b, "XBOX CLOUD GAMING",
                      xbox_items, 2,
                      "SERVICO AINDA NAO DISPONIVEL");
            break;

        case PAGE_GEFORCE:
            draw_list(b, "GEFORCE NOW",
                      geforce_items, 2,
                      "SERVICO AINDA NAO DISPONIVEL");
            break;

        case PAGE_YOUTUBE:
            draw_list(b, "YOUTUBE",
                      youtube_items, 2,
                      "SERVICO AINDA NAO DISPONIVEL");
            break;

        case PAGE_SETTINGS:
            labels[0] = app.sound ? "SOM: LIGADO"
                                  : "SOM: DESLIGADO";
            labels[1] = app.animations ? "ANIMACOES: LIGADAS"
                                       : "ANIMACOES: DESLIGADAS";
            labels[2] = app.fps_priority ?
                        "PRIORIDADE DE DESEMPENHO: ATIVA" :
                        "PRIORIDADE DE DESEMPENHO: DESATIVADA";
            labels[3] = "VOLTAR PARA HOME";
            draw_list(b, "CONFIGURACOES", labels, 4,
                      "SOM E ANIMACOES AINDA NAO IMPLEMENTADOS");
            break;

        case PAGE_CONTROL:
            labels[0] = app.sound ? "SOM: LIGADO"
                                  : "SOM: DESLIGADO";
            labels[1] = "CONFIGURACOES";
            labels[2] = "SAIR DO NEXPLAY";
            draw_list(b, "CENTRO DE CONTROLE", labels, 3,
                      "START OU O PARA FECHAR");
            break;

        default:
            draw_home(b);
            break;
    }
}

/* =====================================================
   DOUBLE BUFFER
   ===================================================== */

static void render_frame(
    gcmContextData *context,
    NexBuffer buffers[FRAMEBUFFER_COUNT],
    int *front,
    int progress)
{
    int back = 1 - *front;

    wait_flip_complete();

    render_page(&buffers[back], progress);

    if (flip_to(context, (u32)back))
        *front = back;
}

/* =====================================================
   NAVEGACAO
   ===================================================== */

static void home(void)
{
    app.page = PAGE_HOME;
    app.selected = 0;
    app.focus_tabs = 0;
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
        if (app.selected == 0)
            home();
        else {
            app.page = PAGE_PROFILE;
            app.selected = 0;
        }
        return;
    }

    if (app.page == PAGE_HOME) {
        if (app.focus_tabs) {
            app.focus_tabs = 0;
            return;
        }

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
        if (app.selected == 0) {
            app.sound = !app.sound;
        } else if (app.selected == 1) {
            app.page = PAGE_SETTINGS;
            app.selected = 0;
        } else {
            exit_requested = 1;
        }
        return;
    }

    if (app.page == PAGE_SETTINGS) {
        if (app.selected == 0)
            app.sound = !app.sound;
        else if (app.selected == 1)
            app.animations = !app.animations;
        else if (app.selected == 2)
            app.fps_priority = !app.fps_priority;
        else
            home();
        return;
    }

    /* Telas de servico/biblioteca/colecoes:
       item 0 ainda nao faz nada, item 1 volta. */
    if (app.selected == 1)
        home();
}

static void go_back(void)
{
    switch (app.page) {
        case PAGE_SPLASH:
            break;

        case PAGE_CONTROL:
            app.page = app.previous_page;
            app.selected = app.previous_selected;
            break;

        case PAGE_HOME:
            app.tab = 0;
            app.selected = 0;
            app.focus_tabs = 0;
            break;

        default:
            home();
            break;
    }
}

static void toggle_options(void)
{
    if (app.page == PAGE_SPLASH)
        return;

    if (app.page == PAGE_CONTROL) {
        go_back();
        return;
    }

    app.previous_page = app.page;
    app.previous_selected = app.selected;
    app.page = PAGE_CONTROL;
    app.selected = 0;
}

static void move_selection(u32 pressed)
{
    int count = item_count();

    if (app.page == PAGE_HOME) {
        if (app.focus_tabs) {
            if (pressed & K_LEFT)
                app.tab = 0;
            if (pressed & K_RIGHT)
                app.tab = 1;
            if (pressed & K_DOWN)
                app.focus_tabs = 0;
        } else {
            if ((pressed & K_LEFT) && app.selected > 0)
                app.selected--;
            if ((pressed & K_RIGHT) && app.selected < count - 1)
                app.selected++;
            if (pressed & K_UP)
                app.focus_tabs = 1;
        }
        return;
    }

    if ((pressed & K_UP) && app.selected > 0)
        app.selected--;

    if ((pressed & K_DOWN) && app.selected < count - 1)
        app.selected++;
}

/* Retorna 1 se algo mudou e precisa redesenhar. */
static int handle_input(u32 pressed)
{
    NexState before = app;

    if (pressed & K_DPAD)
        move_selection(pressed);

    if (app.page == PAGE_HOME) {
        if (pressed & K_L1)
            app.tab = 0;
        if (pressed & K_R1)
            app.tab = 1;
    }

    if (pressed & K_CROSS)
        open_selected();

    if (pressed & K_CIRCLE)
        go_back();

    if (pressed & (K_START | K_TRIANGLE))
        toggle_options();

    if (pressed & K_SELECT)
        app.show_help = !app.show_help;

    return memcmp(&before, &app, sizeof(app)) != 0;
}

/* =====================================================
   CONTROLE
   ===================================================== */

static u32 read_buttons(void)
{
    padInfo info;
    padData data;
    u32 now = 0;

    memset(&info, 0, sizeof(info));
    memset(&data, 0, sizeof(data));

    if (ioPadGetInfo(&info) != 0 || !info.status[0])
        return 0;

    if (ioPadGetData(0, &data) != 0 || data.len == 0)
        return 0;

    if (data.BTN_UP)       now |= K_UP;
    if (data.BTN_DOWN)     now |= K_DOWN;
    if (data.BTN_LEFT)     now |= K_LEFT;
    if (data.BTN_RIGHT)    now |= K_RIGHT;
    if (data.BTN_CROSS)    now |= K_CROSS;
    if (data.BTN_CIRCLE)   now |= K_CIRCLE;
    if (data.BTN_TRIANGLE) now |= K_TRIANGLE;
    if (data.BTN_START)    now |= K_START;
    if (data.BTN_SELECT)   now |= K_SELECT;
    if (data.BTN_L1)       now |= K_L1;
    if (data.BTN_R1)       now |= K_R1;

    return now;
}

/*
 * Devolve so os botoes que acabaram de ser apertados.
 * O D-PAD repete depois de ~0,3 s segurando.
 */
static u32 poll_buttons(void)
{
    static u32 prev = 0;
    static int hold = 0;

    u32 now = read_buttons();
    u32 pressed = now & ~prev;

    if ((now & K_DPAD) && (now & K_DPAD) == (prev & K_DPAD)) {
        ++hold;

        if (hold >= 20 && ((hold - 20) % 6) == 0)
            pressed |= (now & K_DPAD);
    } else {
        hold = 0;
    }

    prev = now;

    return pressed;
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
    app.previous_selected = 0;
    app.tab = 0;
    app.focus_tabs = 0;
    app.profile = 0;
    app.sound = 1;
    app.animations = 1;
    app.fps_priority = 1;
    app.show_help = 1;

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
                render_frame(context, buffers, &front,
                             boot_frame * 100 / BOOT_FRAMES);
            }
        } else {
            u32 pressed = poll_buttons();

            if (pressed)
                changed = handle_input(pressed);

            if (redraw_requested) {
                redraw_requested = 0;
                changed = 1;
            }
        }

        if (changed)
            render_frame(context, buffers, &front, 100);

        usleep(16667);
    }

cleanup:

    if (callback_registered)
        sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);

    if (pad_initialized)
        ioPadEnd();

    if (context != NULL) {
        if (flip_started)
            wait_flip_complete();

        destroy_buffer(&buffers[0]);
        destroy_buffer(&buffers[1]);

        rsxFinish(context, 1);
    }

    if (host_memory != NULL)
        free(host_memory);

    return result;
}
