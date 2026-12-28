#include "gba.h"

// ==========================================
// THANH GHI DMA3 ĐỂ ĐỔ MÀU PHẦN CỨNG SIÊU TỐC
// ==========================================
#define REG_DMA3SAD  *(volatile unsigned int*)(REG_BASE + 0xD4)
#define REG_DMA3DAD  *(volatile unsigned int*)(REG_BASE + 0xD8)
#define REG_DMA3CNT  *(volatile unsigned int*)(REG_BASE + 0xDC)
#define DMA_ENABLE   (1 << 31)
#define DMA_16BIT    (0 << 26)
#define DMA_32BIT    (1 << 26)
#define DMA_SRC_FIX  (2 << 23)

// ==========================================
// THANH GHI ÂM THANH 8-BIT PHẦN CỨNG (PSG GBA)
// ==========================================
#define REG_SOUNDCNT_L *(volatile unsigned short*)(REG_BASE + 0x80)
#define REG_SOUNDCNT_H *(volatile unsigned short*)(REG_BASE + 0x82)
#define REG_SOUNDCNT_X *(volatile unsigned short*)(REG_BASE + 0x84)
#define REG_SOUND1CNT_L *(volatile unsigned short*)(REG_BASE + 0x60)
#define REG_SOUND1CNT_H *(volatile unsigned short*)(REG_BASE + 0x62)
#define REG_SOUND1CNT_X *(volatile unsigned short*)(REG_BASE + 0x64)
#define REG_SOUND4CNT_L *(volatile unsigned short*)(REG_BASE + 0x78)
#define REG_SOUND4CNT_H *(volatile unsigned short*)(REG_BASE + 0x7C)

// ==========================================
// BỘ NHỚ LƯU TRỮ VĨNH VIỄN SRAM (0x0E000000)
// ==========================================
#define SRAM_PTR ((volatile unsigned char*)0x0E000000)

// ==========================================
// CẤU HÌNH LƯỚI & TỌA ĐỘ MÀN HÌNH (240x160)
// ==========================================
#define BOARD_SIZE 8
#define CELL_PX    16
#define BOARD_X    12
#define BOARD_Y    22

#define TRAY_X     156
#define TRAY_CELL  7   // Kích thước mỗi ô của mảnh thu nhỏ ở khay bên phải

// Bảng màu khối gạch (từ index 1 đến 7)
const unsigned short BLOCK_COLORS[8] = {
    RGB8(25, 30, 45),    // 0: Ô trống trên bàn cờ
    RGB8(0, 200, 255),   // 1: Xanh dương sáng
    RGB8(255, 60, 80),   // 2: Đỏ san hô
    RGB8(255, 210, 0),   // 3: Vàng tươi
    RGB8(0, 230, 118),   // 4: Xanh lá ngọc
    RGB8(213, 0, 249),   // 5: Tím neon
    RGB8(255, 120, 0),   // 6: Cam đậm
    RGB8(60, 130, 255)   // 7: Xanh coban
};

// ==========================================
// DANH SÁCH 21 MẢNH GỐC + 1 MẢNH CUSTOM (INDEX 21)
// Lưu dạng lưới tối đa 5x5 (1 = có gạch, 0 = trống)
// ==========================================
typedef struct {
    int w, h;
    unsigned char shape[5][5];
} PieceDef;

#define BASE_PIECES 21
#define CUSTOM_PIECE_ID 21
#define MAX_PIECES 22

PieceDef PIECES[MAX_PIECES] = {
    // 1. Đơn (1x1)
    {1, 1, {{1}}},
    // 2-3. Thanh 2 (1x2, 2x1)
    {2, 1, {{1,1}}},
    {1, 2, {{1},{1}}},
    // 4-5. Thanh 3 (1x3, 3x1)
    {3, 1, {{1,1,1}}},
    {1, 3, {{1},{1},{1}}},
    // 6-7. Thanh 4 (1x4, 4x1)
    {4, 1, {{1,1,1,1}}},
    {1, 4, {{1},{1},{1},{1}}},
    // 8-9. Thanh 5 (1x5, 5x1)
    {5, 1, {{1,1,1,1,1}}},
    {1, 5, {{1},{1},{1},{1},{1}}},
    // 10-11. Vuông (2x2, 3x3)
    {2, 2, {{1,1},{1,1}}},
    {3, 3, {{1,1,1},{1,1,1},{1,1,1}}},
    // 12-15. Góc nhỏ 2x2 (4 hướng)
    {2, 2, {{1,0},{1,1}}},
    {2, 2, {{0,1},{1,1}}},
    {2, 2, {{1,1},{1,0}}},
    {2, 2, {{1,1},{0,1}}},
    // 16-19. Chữ L 3x2 / 2x3
    {2, 3, {{1,0},{1,0},{1,1}}},
    {2, 3, {{0,1},{0,1},{1,1}}},
    {3, 2, {{1,1,1},{1,0,0}}},
    {3, 2, {{1,1,1},{0,0,1}}},
    // 20-21. Chữ T & Z
    {3, 2, {{1,1,1},{0,1,0}}},
    {3, 2, {{1,1,0},{0,1,1}}},
    // 22. Mảnh Custom do người chơi tự vẽ (mặc định hình dấu cộng)
    {3, 3, {{0,1,0},{1,1,1},{0,1,0}}}
};

int has_custom_piece = 0;
unsigned char custom_grid[5][5];
int ed_x = 2, ed_y = 2;
int dirty_editor = 1;

// ==========================================
// TRẠNG THÁI GAME & BIẾN TOÀN CỤC
// ==========================================
unsigned char board[BOARD_SIZE][BOARD_SIZE];

typedef struct {
    int piece_id;
    int color;
    int used;
} TraySlot;

TraySlot tray[3];
int selected_slot = 0;
int cur_x = 3, cur_y = 3;
int prev_cur_x = 3, prev_cur_y = 3;
int prev_piece_id = 0;

// 0 = Đang chơi, 1 = Menu chính, 2 = Trình vẽ Custom Block
int app_state = 1;
int menu_option = 0; // 0 = PLAY GAME, 1 = CUSTOM BLOCK
int dirty_menu = 1;

// Trạng thái tạm dừng (Pause Menu) & chọn hành động khi Game Over
int is_paused = 0;
int pause_option = 0;    // 0 = RESUME, 1 = RESTART, 2 = MENU
int gameover_option = 0; // 0 = RESTART, 1 = MENU

int score = 0;
int high_score = 0;
int combo = 0;
int combo_moves_left = 0; // Số lượt còn lại để giữ combo (tối đa 3 lượt không ăn gạch)
int all_clear_timer = 0;  // Bộ đếm hiển thị banner "UNBELIEVABLE!" khi xóa sạch bàn cờ
int is_game_over = 0;

// Cờ vẽ cục bộ (Dirty Flags) để tránh vẽ lại thừa gây giật
int dirty_full_board = 1;
int dirty_cursor = 1;
int dirty_tray = 1;
int dirty_hud = 1;
int dirty_overlay = 0;

unsigned short current_keys = 0, previous_keys = 0;
int move_cooldown = 0;
unsigned int rng_seed = 123456789;

// Hiệu ứng hạt nổ gọn trong phạm vi bàn cờ
int particle_x[16], particle_y[16], particle_vx[16], particle_vy[16];
unsigned short particle_col[16];
int particle_life = 0;

// Hàng đợi chuỗi nốt nhạc 8-bit không chặn khung hình + bộ đếm tự ngắt tiếng
unsigned short sfx_notes[10];
unsigned char  sfx_sweep[10];
unsigned char  sfx_dur[10];
unsigned char  sfx_env_step[10];
unsigned char  sfx_hw_len[10];
int sfx_len = 0;
int sfx_idx = 0;
int sfx_timer = 0;
int sfx_gate = 0;

// ==========================================
// LƯU & ĐỌC DỮ LIỆU VĨNH VIỄN VÀO SRAM GBA
// ==========================================
void save_sram_data() {
    SRAM_PTR[0] = 'G';
    SRAM_PTR[1] = 'B';
    SRAM_PTR[2] = 'A';
    SRAM_PTR[3] = '1';

    SRAM_PTR[4] = (unsigned char)(high_score & 0xFF);
    SRAM_PTR[5] = (unsigned char)((high_score >> 8) & 0xFF);
    SRAM_PTR[6] = (unsigned char)((high_score >> 16) & 0xFF);
    SRAM_PTR[7] = (unsigned char)((high_score >> 24) & 0xFF);

    SRAM_PTR[8] = (unsigned char)(has_custom_piece ? 1 : 0);
    for (int r = 0; r < 5; r++) {
        for (int c = 0; c < 5; c++) {
            SRAM_PTR[9 + r * 5 + c] = custom_grid[r][c] ? 1 : 0;
        }
    }
}

void rebuild_custom_piece_from_grid() {
    int min_r = 5, max_r = -1, min_c = 5, max_c = -1;
    for (int r = 0; r < 5; r++) {
        for (int c = 0; c < 5; c++) {
            if (custom_grid[r][c]) {
                if (r < min_r) min_r = r;
                if (r > max_r) max_r = r;
                if (c < min_c) min_c = c;
                if (c > max_c) max_c = c;
            }
        }
    }

    for (int r = 0; r < 5; r++) {
        for (int c = 0; c < 5; c++) {
            PIECES[CUSTOM_PIECE_ID].shape[r][c] = 0;
        }
    }

    if (max_r == -1) {
        has_custom_piece = 0;
        PIECES[CUSTOM_PIECE_ID].w = 1;
        PIECES[CUSTOM_PIECE_ID].h = 1;
        PIECES[CUSTOM_PIECE_ID].shape[0][0] = 1;
        return;
    }

    has_custom_piece = 1;
    PIECES[CUSTOM_PIECE_ID].w = max_c - min_c + 1;
    PIECES[CUSTOM_PIECE_ID].h = max_r - min_r + 1;
    for (int r = min_r; r <= max_r; r++) {
        for (int c = min_c; c <= max_c; c++) {
            PIECES[CUSTOM_PIECE_ID].shape[r - min_r][c - min_c] = custom_grid[r][c];
        }
    }
}

void load_sram_data() {
    for (int r = 0; r < 5; r++) {
        for (int c = 0; c < 5; c++) {
            custom_grid[r][c] = 0;
        }
    }
    custom_grid[1][2] = 1;
    custom_grid[2][1] = 1; custom_grid[2][2] = 1; custom_grid[2][3] = 1;
    custom_grid[3][2] = 1;
    has_custom_piece = 0;

    if (SRAM_PTR[0] == 'G' && SRAM_PTR[1] == 'B' && SRAM_PTR[2] == 'A' && SRAM_PTR[3] == '1') {
        high_score = (int)SRAM_PTR[4] |
                     ((int)SRAM_PTR[5] << 8) |
                     ((int)SRAM_PTR[6] << 16) |
                     ((int)SRAM_PTR[7] << 24);
        if (high_score < 0 || high_score > 9999999) high_score = 0;

        int saved_flag = SRAM_PTR[8];
        for (int r = 0; r < 5; r++) {
            for (int c = 0; c < 5; c++) {
                custom_grid[r][c] = (SRAM_PTR[9 + r * 5 + c] == 1) ? 1 : 0;
            }
        }
        rebuild_custom_piece_from_grid();
        if (!saved_flag) has_custom_piece = 0;
    } else {
        high_score = 0;
        save_sram_data();
    }
}

// ==========================================
// HỆ THỐNG HIỆU ỨNG ÂM THANH 8-BIT (PSG)
// ==========================================
void init_sound() {
    REG_SOUNDCNT_X = 0;
    REG_SOUNDCNT_X = (1 << 7);
    REG_SOUNDCNT_L = 0x9977;
    REG_SOUNDCNT_H = 2;
    REG_SOUND1CNT_H = 0;
    REG_SOUND4CNT_L = 0;
}

void silence_ch1() {
    REG_SOUND1CNT_L = 0;
    REG_SOUND1CNT_H = 0;
    REG_SOUND1CNT_X = (1 << 15);
}

void play_tone_ch1(unsigned short freq, unsigned char sweep, unsigned char duty, unsigned char env_vol, unsigned char env_step, unsigned char hw_len, int gate_frames) {
    REG_SOUND1CNT_L = sweep;
    REG_SOUND1CNT_H = (duty << 6) | (env_vol << 12) | (env_step << 8) | (hw_len & 0x3F);
    REG_SOUND1CNT_X = (freq & 0x7FF) | (1 << 14) | (1 << 15);
    sfx_gate = gate_frames;
}

void play_noise_ch4(unsigned char env_vol, unsigned char env_step, unsigned char shift, unsigned char div_ratio, unsigned char hw_len) {
    REG_SOUND4CNT_L = (env_vol << 12) | (env_step << 8) | (hw_len & 0x3F);
    REG_SOUND4CNT_H = (shift << 4) | div_ratio | (1 << 14) | (1 << 15);
}

void update_sfx() {
    if (sfx_gate > 0) {
        sfx_gate--;
        if (sfx_gate == 0 && sfx_idx >= sfx_len) {
            silence_ch1();
        }
    }
    if (sfx_idx >= sfx_len) return;
    if (sfx_timer > 0) {
        sfx_timer--;
        return;
    }
    int dur = sfx_dur[sfx_idx];
    unsigned char step = sfx_env_step[sfx_idx];
    unsigned char hlen = sfx_hw_len[sfx_idx];
    play_tone_ch1(sfx_notes[sfx_idx], sfx_sweep[sfx_idx], 2, 12, step, hlen, dur + 2);
    sfx_timer = dur;
    sfx_idx++;
}

void sfx_move() {
    if (sfx_idx < sfx_len) return;
    play_tone_ch1(1420, 0x00, 1, 5, 1, 56, 2);
}

void sfx_switch() {
    if (sfx_idx < sfx_len) return;
    play_tone_ch1(1580, 0x12, 2, 7, 1, 52, 3);
}

void sfx_error() {
    sfx_len = 0;
    sfx_idx = 0;
    play_tone_ch1(520, 0x1B, 2, 9, 1, 48, 5);
}

void sfx_place() {
    sfx_notes[0] = 980;  sfx_sweep[0] = 0x11; sfx_dur[0] = 2; sfx_env_step[0] = 1; sfx_hw_len[0] = 48;
    sfx_notes[1] = 1280; sfx_sweep[1] = 0x00; sfx_dur[1] = 3; sfx_env_step[1] = 1; sfx_hw_len[1] = 48;
    sfx_len = 2; sfx_idx = 0; sfx_timer = 0;
}

// Celebratory major-chord fanfare arpeggio for clearing rows/columns
void sfx_clear(int lines, int current_combo) {
    static const unsigned short BASE_CHORDS[4][4] = {
        { 1798, 1849, 1881, 1923 }, // C5 - E5 - G5 - C6
        { 1825, 1872, 1902, 1936 }, // D5 - F#5 - A5 - D6 (Combo x2)
        { 1849, 1891, 1916, 1949 }, // E5 - G#5 - B5 - E6 (Combo x3)
        { 1881, 1916, 1936, 1964 }  // G5 - B5 - D6 - G6 (Combo x4+)
    };

    int tier = current_combo - 1;
    if (tier < 0) tier = 0;
    if (tier > 3) tier = 3;

    sfx_notes[0] = BASE_CHORDS[tier][0]; sfx_sweep[0] = 0x00; sfx_dur[0] = 3; sfx_env_step[0] = 2; sfx_hw_len[0] = 44;
    sfx_notes[1] = BASE_CHORDS[tier][1]; sfx_sweep[1] = 0x00; sfx_dur[1] = 3; sfx_env_step[1] = 2; sfx_hw_len[1] = 44;
    sfx_notes[2] = BASE_CHORDS[tier][2]; sfx_sweep[2] = 0x00; sfx_dur[2] = 3; sfx_env_step[2] = 2; sfx_hw_len[2] = 44;

    if (lines >= 2) {
        sfx_notes[3] = BASE_CHORDS[tier][3]; sfx_sweep[3] = 0x00; sfx_dur[3] = 4;  sfx_env_step[3] = 2; sfx_hw_len[3] = 40;
        sfx_notes[4] = (tier >= 2) ? 1985 : 1964;
        sfx_sweep[4] = 0x00; sfx_dur[4] = 11; sfx_env_step[4] = 3; sfx_hw_len[4] = 12;
        sfx_len = 5;
    } else {
        sfx_notes[3] = BASE_CHORDS[tier][3]; sfx_sweep[3] = 0x00; sfx_dur[3] = 10; sfx_env_step[3] = 3; sfx_hw_len[3] = 16;
        sfx_len = 4;
    }

    sfx_idx = 0;
    sfx_timer = 0;
    play_noise_ch4(6, 1, 1, 1, 52);
}

// Grand royal fanfare when wiping the entire 8x8 board ("UNBELIEVABLE!")
void sfx_all_clear() {
    sfx_notes[0] = 1798; sfx_sweep[0] = 0x00; sfx_dur[0] = 3;  sfx_env_step[0] = 2; sfx_hw_len[0] = 44; // C5
    sfx_notes[1] = 1849; sfx_sweep[1] = 0x00; sfx_dur[1] = 3;  sfx_env_step[1] = 2; sfx_hw_len[1] = 44; // E5
    sfx_notes[2] = 1881; sfx_sweep[2] = 0x00; sfx_dur[2] = 3;  sfx_env_step[2] = 2; sfx_hw_len[2] = 44; // G5
    sfx_notes[3] = 1923; sfx_sweep[3] = 0x00; sfx_dur[3] = 4;  sfx_env_step[3] = 2; sfx_hw_len[3] = 40; // C6
    sfx_notes[4] = 1949; sfx_sweep[4] = 0x00; sfx_dur[4] = 4;  sfx_env_step[4] = 2; sfx_hw_len[4] = 40; // E6
    sfx_notes[5] = 1964; sfx_sweep[5] = 0x00; sfx_dur[5] = 5;  sfx_env_step[5] = 2; sfx_hw_len[5] = 36; // G6
    sfx_notes[6] = 1985; sfx_sweep[6] = 0x00; sfx_dur[6] = 16; sfx_env_step[6] = 4; sfx_hw_len[6] = 4;  // C7 sustained!
    sfx_len = 7;
    sfx_idx = 0;
    sfx_timer = 0;
    play_noise_ch4(8, 2, 1, 1, 40);
}

void sfx_gameover() {
    sfx_notes[0] = 1200; sfx_sweep[0] = 0x00; sfx_dur[0] = 5; sfx_env_step[0] = 1; sfx_hw_len[0] = 48;
    sfx_notes[1] = 1050; sfx_sweep[1] = 0x00; sfx_dur[1] = 5; sfx_env_step[1] = 1; sfx_hw_len[1] = 48;
    sfx_notes[2] = 880;  sfx_sweep[2] = 0x00; sfx_dur[2] = 5; sfx_env_step[2] = 1; sfx_hw_len[2] = 48;
    sfx_notes[3] = 650;  sfx_sweep[3] = 0x1B; sfx_dur[3] = 8; sfx_env_step[3] = 1; sfx_hw_len[3] = 48;
    sfx_len = 4; sfx_idx = 0; sfx_timer = 0;
    play_noise_ch4(10, 2, 6, 3, 40);
}

// ==========================================
// HÀM TIỆN ÍCH & PHẦN CỨNG GBA
// ==========================================
void VBlankIntrWait() {
    volatile unsigned short* reg_vcount = (volatile unsigned short*)0x04000006;
    while (*reg_vcount >= 160);
    while (*reg_vcount < 160);
}

void scanKeys() {
    previous_keys = current_keys;
    current_keys = ~REG_KEYINPUT;
}
unsigned short keysDown() { return current_keys & ~previous_keys; }
unsigned short keysHeld() { return current_keys; }

int next_rand(int max) {
    rng_seed = rng_seed * 1664525 + 1013904223;
    return ((rng_seed >> 16) & 0x7FFF) % max;
}

void clear_screen_dma(unsigned short color) {
    volatile unsigned int col32 = ((unsigned int)color << 16) | color;
    REG_DMA3SAD = (unsigned int)&col32;
    REG_DMA3DAD = (unsigned int)MODE3_FB;
    REG_DMA3CNT = (SCREEN_WIDTH * SCREEN_HEIGHT / 2) | DMA_ENABLE | DMA_32BIT | DMA_SRC_FIX;
}

void fill_rect(int x, int y, int w, int h, unsigned short color) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_WIDTH) w = SCREEN_WIDTH - x;
    if (y + h > SCREEN_HEIGHT) h = SCREEN_HEIGHT - y;
    if (w <= 0 || h <= 0) return;

    volatile unsigned short col16 = color;
    for (int py = y; py < y + h; py++) {
        REG_DMA3SAD = (unsigned int)&col16;
        REG_DMA3DAD = (unsigned int)&MODE3_FB[py][x];
        REG_DMA3CNT = w | DMA_ENABLE | DMA_16BIT | DMA_SRC_FIX;
    }
}

void draw_block_3d(int x, int y, int size, unsigned short base_color) {
    unsigned short r = (base_color & 0x1F);
    unsigned short g = (base_color >> 5) & 0x1F;
    unsigned short b = (base_color >> 10) & 0x1F;

    unsigned short light = ((b + 6 > 31 ? 31 : b + 6) << 10) |
                           ((g + 6 > 31 ? 31 : g + 6) << 5) |
                           (r + 6 > 31 ? 31 : r + 6);
    unsigned short dark  = ((b > 6 ? b - 6 : 0) << 10) |
                           ((g > 6 ? g - 6 : 0) << 5) |
                           (r > 6 ? r - 6 : 0);

    fill_rect(x, y, size, size, dark);
    fill_rect(x, y, size - 1, size - 1, light);
    fill_rect(x + 1, y + 1, size - 2, size - 2, base_color);
}

unsigned short darken_ghost_color(unsigned short base_color) {
    unsigned short r = (base_color & 0x1F) * 45 / 100;
    unsigned short g = ((base_color >> 5) & 0x1F) * 45 / 100;
    unsigned short b = ((base_color >> 10) & 0x1F) * 45 / 100;
    return (b << 10) | (g << 5) | r;
}

void draw_single_board_cell(int gx, int gy) {
    if (gx < 0 || gx >= BOARD_SIZE || gy < 0 || gy >= BOARD_SIZE) return;
    int px = BOARD_X + gx * CELL_PX;
    int py = BOARD_Y + gy * CELL_PX;
    unsigned char cell = board[gy][gx];
    if (cell == 0) {
        fill_rect(px, py, CELL_PX, CELL_PX, RGB8(50, 60, 90));
        fill_rect(px + 1, py + 1, CELL_PX - 2, CELL_PX - 2, BLOCK_COLORS[0]);
    } else {
        draw_block_3d(px, py, CELL_PX, BLOCK_COLORS[cell]);
    }
}

void draw_digit(int start_x, int start_y, int digit, unsigned short color) {
    if (digit < 0 || digit > 9) return;
    const unsigned char EXTRA_DIGITS[4][5] = {
        {7,4,7,5,7}, // 6
        {7,1,1,2,2}, // 7
        {7,5,7,5,7}, // 8
        {7,5,7,1,7}  // 9
    };
    for (int r = 0; r < 5; r++) {
        unsigned char bits = (digit < 6) ? NUM_FONT[digit][r] : EXTRA_DIGITS[digit - 6][r];
        for (int c = 0; c < 3; c++) {
            if ((bits >> (2 - c)) & 1) {
                int px = start_x + c, py = start_y + r;
                if (px >= 0 && px < SCREEN_WIDTH && py >= 0 && py < SCREEN_HEIGHT)
                    MODE3_FB[py][px] = color;
            }
        }
    }
}

void draw_number(int x, int y, int num, unsigned short color) {
    if (num == 0) {
        draw_digit(x, y, 0, color);
        return;
    }
    int digits[8];
    int count = 0;
    while (num > 0 && count < 8) {
        digits[count++] = num % 10;
        num /= 10;
    }
    for (int i = 0; i < count; i++) {
        draw_digit(x + i * 5, y, digits[count - 1 - i], color);
    }
}

void draw_letter_scaled(int start_x, int start_y, char ch, int scale, unsigned short color) {
    unsigned char glyph[5] = {0, 0, 0, 0, 0};
    switch (ch) {
        case 'A': glyph[0]=2; glyph[1]=5; glyph[2]=7; glyph[3]=5; glyph[4]=5; break;
        case 'B': glyph[0]=6; glyph[1]=5; glyph[2]=6; glyph[3]=5; glyph[4]=6; break;
        case 'C': glyph[0]=7; glyph[1]=4; glyph[2]=4; glyph[3]=4; glyph[4]=7; break;
        case 'D': glyph[0]=6; glyph[1]=5; glyph[2]=5; glyph[3]=5; glyph[4]=6; break;
        case 'E': glyph[0]=7; glyph[1]=4; glyph[2]=7; glyph[3]=4; glyph[4]=7; break;
        case 'F': glyph[0]=7; glyph[1]=4; glyph[2]=7; glyph[3]=4; glyph[4]=4; break;
        case 'G': glyph[0]=7; glyph[1]=4; glyph[2]=5; glyph[3]=5; glyph[4]=7; break;
        case 'I': glyph[0]=7; glyph[1]=2; glyph[2]=2; glyph[3]=2; glyph[4]=7; break;
        case 'K': glyph[0]=5; glyph[1]=5; glyph[2]=6; glyph[3]=5; glyph[4]=5; break;
        case 'L': glyph[0]=4; glyph[1]=4; glyph[2]=4; glyph[3]=4; glyph[4]=7; break;
        case 'M': glyph[0]=5; glyph[1]=7; glyph[2]=5; glyph[3]=5; glyph[4]=5; break;
        case 'N': glyph[0]=5; glyph[1]=7; glyph[2]=7; glyph[3]=5; glyph[4]=5; break;
        case 'O': glyph[0]=7; glyph[1]=5; glyph[2]=5; glyph[3]=5; glyph[4]=7; break;
        case 'P': glyph[0]=7; glyph[1]=5; glyph[2]=7; glyph[3]=4; glyph[4]=4; break;
        case 'R': glyph[0]=6; glyph[1]=5; glyph[2]=6; glyph[3]=5; glyph[4]=5; break;
        case 'S': glyph[0]=7; glyph[1]=4; glyph[2]=7; glyph[3]=1; glyph[4]=7; break;
        case 'T': glyph[0]=7; glyph[1]=2; glyph[2]=2; glyph[3]=2; glyph[4]=2; break;
        case 'U': glyph[0]=5; glyph[1]=5; glyph[2]=5; glyph[3]=5; glyph[4]=7; break;
        case 'V': glyph[0]=5; glyph[1]=5; glyph[2]=5; glyph[3]=5; glyph[4]=2; break;
        case 'W': glyph[0]=5; glyph[1]=5; glyph[2]=5; glyph[3]=7; glyph[4]=5; break;
        case 'X': glyph[0]=5; glyph[1]=5; glyph[2]=2; glyph[3]=5; glyph[4]=5; break;
        case 'Y': glyph[0]=5; glyph[1]=5; glyph[2]=2; glyph[3]=2; glyph[4]=2; break;
        case ':': glyph[0]=0; glyph[1]=2; glyph[2]=0; glyph[3]=2; glyph[4]=0; break;
        case '/': glyph[0]=1; glyph[1]=1; glyph[2]=2; glyph[3]=4; glyph[4]=4; break;
        case '!': glyph[0]=2; glyph[1]=2; glyph[2]=2; glyph[3]=0; glyph[4]=2; break;
        case '+': glyph[0]=0; glyph[1]=2; glyph[2]=7; glyph[3]=2; glyph[4]=0; break;
        default: return;
    }
    for (int r = 0; r < 5; r++) {
        for (int c = 0; c < 3; c++) {
            if ((glyph[r] >> (2 - c)) & 1) {
                fill_rect(start_x + c * scale, start_y + r * scale, scale, scale, color);
            }
        }
    }
}

void draw_text_3x5(int x, int y, const char* str, unsigned short color) {
    for (int i = 0; str[i] != '\0'; i++) {
        draw_letter_scaled(x + i * 5, y, str[i], 1, color);
    }
}

void draw_text_scaled(int x, int y, const char* str, int scale, unsigned short color) {
    int step = 4 * scale;
    for (int i = 0; str[i] != '\0'; i++) {
        draw_letter_scaled(x + i * step, y, str[i], scale, color);
    }
}

// ==========================================
// MÀN HÌNH MENU CHÍNH (GAMEBLAST ADVANCE)
// ==========================================
void render_menu() {
    clear_screen_dma(RGB8(16, 20, 32));

    fill_rect(10, 8, 220, 2, RGB8(50, 60, 90));
    fill_rect(10, 150, 220, 2, RGB8(50, 60, 90));

    // Tiêu đề lớn: GAMEBLAST ADVANCE
    draw_text_scaled(67, 19, "GAMEBLAST", 3, RGB8(10, 12, 20));
    draw_text_scaled(66, 18, "GAMEBLAST", 3, RGB8(0, 210, 255));
    draw_text_scaled(92, 38, "ADVANCE", 2, RGB8(255, 215, 0));

    // Vẽ 3 khối minh họa ở giữa
    draw_block_3d(44, 56, 10, BLOCK_COLORS[6]);
    draw_block_3d(44, 66, 10, BLOCK_COLORS[6]);
    draw_block_3d(44, 76, 10, BLOCK_COLORS[6]);
    draw_block_3d(54, 76, 10, BLOCK_COLORS[6]);

    draw_block_3d(110, 60, 10, BLOCK_COLORS[4]);
    draw_block_3d(120, 60, 10, BLOCK_COLORS[4]);
    draw_block_3d(110, 70, 10, BLOCK_COLORS[4]);
    draw_block_3d(120, 70, 10, BLOCK_COLORS[4]);

    if (has_custom_piece) {
        const PieceDef* cp = &PIECES[CUSTOM_PIECE_ID];
        int ox = 164 + (36 - cp->w * 6) / 2;
        int oy = 56 + (30 - cp->h * 6) / 2;
        for (int r = 0; r < cp->h; r++) {
            for (int c = 0; c < cp->w; c++) {
                if (cp->shape[r][c]) draw_block_3d(ox + c * 6, oy + r * 6, 6, BLOCK_COLORS[5]);
            }
        }
    } else {
        draw_block_3d(166, 60, 10, BLOCK_COLORS[2]);
        draw_block_3d(176, 60, 10, BLOCK_COLORS[2]);
        draw_block_3d(186, 60, 10, BLOCK_COLORS[2]);
        draw_block_3d(176, 70, 10, BLOCK_COLORS[2]);
    }

    // Kỷ lục BEST lưu từ SRAM
    draw_text_3x5(86, 94, "BEST:", RGB8(180, 190, 210));
    draw_number(114, 94, high_score, RGB8(255, 215, 0));

    // Nút 1: PLAY GAME
    unsigned short bg0 = (menu_option == 0) ? RGB8(0, 130, 200) : RGB8(28, 34, 52);
    unsigned short bd0 = (menu_option == 0) ? RGB8(255, 215, 0) : RGB8(45, 52, 78);
    fill_rect(64, 106, 112, 16, bd0);
    fill_rect(65, 107, 110, 14, bg0);
    draw_text_3x5(98, 112, "PLAY GAME", RGB8(255, 255, 255));

    // Nút 2: CUSTOM BLOCK (kèm trạng thái ON/OFF)
    unsigned short bg1 = (menu_option == 1) ? RGB8(140, 40, 190) : RGB8(28, 34, 52);
    unsigned short bd1 = (menu_option == 1) ? RGB8(255, 215, 0) : RGB8(45, 52, 78);
    fill_rect(64, 126, 112, 16, bd1);
    fill_rect(65, 127, 110, 14, bg1);
    if (has_custom_piece) {
        draw_text_3x5(74, 132, "CUSTOM BLOCK:ON", RGB8(120, 255, 160));
    } else {
        draw_text_3x5(72, 132, "CUSTOM BLOCK:OFF", RGB8(220, 220, 235));
    }
}

// ==========================================
// TRÌNH VẼ CUSTOM BLOCK (LƯỚI 5x5)
// ==========================================
void render_custom_editor() {
    clear_screen_dma(RGB8(16, 20, 32));

    draw_text_scaled(56, 10, "DRAW CUSTOM BLOCK", 2, RGB8(0, 210, 255));

    int grid_x = 24, grid_y = 34, cell = 20;
    fill_rect(grid_x - 2, grid_y - 2, 5 * cell + 4, 5 * cell + 4, RGB8(65, 78, 115));

    for (int r = 0; r < 5; r++) {
        for (int c = 0; c < 5; c++) {
            int px = grid_x + c * cell;
            int py = grid_y + r * cell;
            if (custom_grid[r][c]) {
                draw_block_3d(px, py, cell, BLOCK_COLORS[5]);
            } else {
                fill_rect(px, py, cell, cell, RGB8(45, 55, 82));
                fill_rect(px + 1, py + 1, cell - 2, cell - 2, RGB8(24, 28, 42));
            }
            if (r == ed_y && c == ed_x) {
                fill_rect(px, py, cell, 2, RGB8(255, 215, 0));
                fill_rect(px, py + cell - 2, cell, 2, RGB8(255, 215, 0));
                fill_rect(px, py, 2, cell, RGB8(255, 215, 0));
                fill_rect(px + cell - 2, py, 2, cell, RGB8(255, 215, 0));
            }
        }
    }

    int info_x = 140;
    draw_text_3x5(info_x, 38, "D-PAD: MOVE", RGB8(220, 230, 250));
    draw_text_3x5(info_x, 54, "A: DRAW/ERASE", RGB8(120, 255, 160));
    draw_text_3x5(info_x, 70, "B: CLEAR ALL", RGB8(255, 120, 120));
    draw_text_3x5(info_x, 86, "START: SAVE", RGB8(255, 215, 0));

    fill_rect(info_x, 102, 76, 36, RGB8(45, 52, 78));
    fill_rect(info_x + 1, 103, 74, 34, RGB8(22, 26, 42));
    if (has_custom_piece) {
        const PieceDef* cp = &PIECES[CUSTOM_PIECE_ID];
        int ox = info_x + (76 - cp->w * 6) / 2;
        int oy = 102 + (36 - cp->h * 6) / 2;
        for (int r = 0; r < cp->h; r++) {
            for (int c = 0; c < cp->w; c++) {
                if (cp->shape[r][c]) draw_block_3d(ox + c * 6, oy + r * 6, 6, BLOCK_COLORS[5]);
            }
        }
    } else {
        draw_text_3x5(info_x + 22, 118, "EMPTY", RGB8(140, 150, 170));
    }
}

// ==========================================
// LOGIC GAME BLOCK BLAST & SMART RNG
// ==========================================
int get_active_piece_count() {
    return has_custom_piece ? MAX_PIECES : BASE_PIECES;
}

int can_place_piece(int piece_id, int gx, int gy) {
    const PieceDef* p = &PIECES[piece_id];
    if (gx < 0 || gy < 0 || gx + p->w > BOARD_SIZE || gy + p->h > BOARD_SIZE) return 0;
    for (int r = 0; r < p->h; r++) {
        for (int c = 0; c < p->w; c++) {
            if (p->shape[r][c] && board[gy + r][gx + c] != 0) return 0;
        }
    }
    return 1;
}

int can_any_slot_fit() {
    for (int s = 0; s < 3; s++) {
        if (tray[s].used) continue;
        for (int y = 0; y < BOARD_SIZE; y++) {
            for (int x = 0; x < BOARD_SIZE; x++) {
                if (can_place_piece(tray[s].piece_id, x, y)) return 1;
            }
        }
    }
    return 0;
}

void clamp_cursor_to_piece() {
    const PieceDef* p = &PIECES[tray[selected_slot].piece_id];
    if (cur_x + p->w > BOARD_SIZE) cur_x = BOARD_SIZE - p->w;
    if (cur_y + p->h > BOARD_SIZE) cur_y = BOARD_SIZE - p->h;
    if (cur_x < 0) cur_x = 0;
    if (cur_y < 0) cur_y = 0;
}

int evaluate_piece_potential(int piece_id) {
    const PieceDef* p = &PIECES[piece_id];
    int best = 0;
    for (int gy = 0; gy <= BOARD_SIZE - p->h; gy++) {
        for (int gx = 0; gx <= BOARD_SIZE - p->w; gx++) {
            if (!can_place_piece(piece_id, gx, gy)) continue;
            if (best < 1) best = 1;

            int clears = 0;
            for (int r = gy; r < gy + p->h; r++) {
                int full = 1;
                for (int c = 0; c < BOARD_SIZE; c++) {
                    int covered = (c >= gx && c < gx + p->w) ? p->shape[r - gy][c - gx] : 0;
                    if (!board[r][c] && !covered) { full = 0; break; }
                }
                if (full) clears++;
            }
            for (int c = gx; c < gx + p->w; c++) {
                int full = 1;
                for (int r = 0; r < BOARD_SIZE; r++) {
                    int covered = (r >= gy && r < gy + p->h) ? p->shape[r - gy][c - gx] : 0;
                    if (!board[r][c] && !covered) { full = 0; break; }
                }
                if (full) clears++;
            }
            if (1 + clears > best) best = 1 + clears;
        }
    }
    return best;
}

void refill_tray() {
    int total_pieces = get_active_piece_count();
    int empty_cells = 0;
    for (int r = 0; r < BOARD_SIZE; r++) {
        for (int c = 0; c < BOARD_SIZE; c++) {
            if (board[r][c] == 0) empty_cells++;
        }
    }

    int pot[MAX_PIECES];
    int fit_list[MAX_PIECES], fit_count = 0;
    int clear_list[MAX_PIECES], clear_count = 0;

    for (int i = 0; i < total_pieces; i++) {
        pot[i] = evaluate_piece_potential(i);
        if (pot[i] >= 1) fit_list[fit_count++] = i;
        if (pot[i] >= 2) clear_list[clear_count++] = i;
    }

    int small_fit[MAX_PIECES], small_count = 0;
    for (int i = 0; i < fit_count; i++) {
        int id = fit_list[i];
        if (PIECES[id].w <= 3 && PIECES[id].h <= 3 && id != 10) {
            small_fit[small_count++] = id;
        }
    }

    for (int s = 0; s < 3; s++) {
        int chosen = next_rand(total_pieces);

        if (s == 0 && fit_count > 0) {
            if (empty_cells < 28 && clear_count > 0 && next_rand(100) < 75) {
                chosen = clear_list[next_rand(clear_count)];
            } else if (empty_cells < 22 && small_count > 0) {
                chosen = small_fit[next_rand(small_count)];
            } else {
                chosen = fit_list[next_rand(fit_count)];
            }
        } else {
            for (int attempt = 0; attempt < 8; attempt++) {
                int cand = next_rand(total_pieces);

                if (has_custom_piece && s == 2 && attempt == 0 && next_rand(100) < 25) {
                    cand = CUSTOM_PIECE_ID;
                }

                int dup = 0;
                for (int prev = 0; prev < s; prev++) {
                    if (tray[prev].piece_id == cand) { dup = 1; break; }
                }
                if (dup && attempt < 5) continue;

                int is_huge = (cand == 10 || cand == 7 || cand == 8);
                if (empty_cells < 24 && is_huge && next_rand(100) < 80) continue;

                if (empty_cells < 26 && clear_count > 0 && s == 1 && next_rand(100) < 50) {
                    cand = clear_list[next_rand(clear_count)];
                }

                chosen = cand;
                break;
            }
        }

        tray[s].piece_id = chosen;
        tray[s].color = (chosen == CUSTOM_PIECE_ID) ? 5 : (1 + next_rand(7));
        tray[s].used = 0;
    }

    selected_slot = 0;
    clamp_cursor_to_piece();
    dirty_tray = 1;
}

void spawn_clear_particles(int gx, int gy, unsigned short col) {
    int idx = (gx + gy * 3) % 16;
    particle_x[idx] = BOARD_X + gx * CELL_PX + 8;
    particle_y[idx] = BOARD_Y + gy * CELL_PX + 8;
    particle_vx[idx] = ((gx % 3) - 1) * 2;
    particle_vy[idx] = ((gy % 3) - 1) * 2;
    particle_col[idx] = col;
    particle_life = 10;
}

int is_board_completely_empty() {
    for (int r = 0; r < BOARD_SIZE; r++) {
        for (int c = 0; c < BOARD_SIZE; c++) {
            if (board[r][c] != 0) return 0;
        }
    }
    return 1;
}

void place_and_clear() {
    TraySlot* slot = &tray[selected_slot];
    const PieceDef* p = &PIECES[slot->piece_id];
    int placed_blocks = 0;

    for (int r = 0; r < p->h; r++) {
        for (int c = 0; c < p->w; c++) {
            if (p->shape[r][c]) {
                board[cur_y + r][cur_x + c] = slot->color;
                placed_blocks++;
            }
        }
    }
    score += placed_blocks;
    slot->used = 1;

    int full_row[BOARD_SIZE] = {0};
    int full_col[BOARD_SIZE] = {0};
    int lines_cleared = 0;

    for (int r = 0; r < BOARD_SIZE; r++) {
        int full = 1;
        for (int c = 0; c < BOARD_SIZE; c++) {
            if (board[r][c] == 0) { full = 0; break; }
        }
        if (full) { full_row[r] = 1; lines_cleared++; }
    }

    for (int c = 0; c < BOARD_SIZE; c++) {
        int full = 1;
        for (int r = 0; r < BOARD_SIZE; r++) {
            if (board[r][c] == 0) { full = 0; break; }
        }
        if (full) { full_col[c] = 1; lines_cleared++; }
    }

    if (lines_cleared > 0) {
        // Tăng chuỗi combo và nạp lại 3 lượt ân hạn
        combo++;
        combo_moves_left = 3;

        for (int r = 0; r < BOARD_SIZE; r++) {
            for (int c = 0; c < BOARD_SIZE; c++) {
                if (full_row[r] || full_col[c]) {
                    spawn_clear_particles(c, r, BLOCK_COLORS[board[r][c]]);
                    board[r][c] = 0;
                }
            }
        }
        score += lines_cleared * 10 * combo;

        // Kiểm tra "UNBELIEVABLE!" (xóa sạch toàn bộ bàn cờ 8x8)
        if (is_board_completely_empty()) {
            score += 300;
            all_clear_timer = 85; // Hiển thị banner trong ~1.4 giây
            dirty_overlay = 1;
            sfx_all_clear();
        } else {
            sfx_clear(lines_cleared, combo);
        }
    } else {
        // Không ăn hàng/cột nào: trừ 1 lượt ân hạn, hết 3 lượt mới reset combo
        if (combo > 0) {
            combo_moves_left--;
            if (combo_moves_left <= 0) {
                combo = 0;
                combo_moves_left = 0;
            }
        }
        sfx_place();
    }

    if (score > high_score) {
        high_score = score;
        save_sram_data();
    }

    int all_used = 1;
    for (int i = 0; i < 3; i++) {
        if (!tray[i].used) {
            all_used = 0;
            selected_slot = i;
            clamp_cursor_to_piece();
            break;
        }
    }
    if (all_used) {
        refill_tray();
    }

    if (!can_any_slot_fit()) {
        is_game_over = 1;
        gameover_option = 0;
        all_clear_timer = 0;
        dirty_overlay = 1;
        sfx_gameover();
    }

    dirty_full_board = 1;
    dirty_cursor = 1;
    dirty_tray = 1;
    dirty_hud = 1;
}

void reset_game() {
    for (int r = 0; r < BOARD_SIZE; r++) {
        for (int c = 0; c < BOARD_SIZE; c++) {
            board[r][c] = 0;
        }
    }
    score = 0;
    combo = 0;
    combo_moves_left = 0;
    all_clear_timer = 0;
    is_game_over = 0;
    is_paused = 0;
    pause_option = 0;
    gameover_option = 0;
    particle_life = 0;
    cur_x = 3;
    cur_y = 3;
    refill_tray();
    prev_cur_x = cur_x;
    prev_cur_y = cur_y;
    prev_piece_id = tray[selected_slot].piece_id;

    clear_screen_dma(RGB8(16, 20, 32));
    fill_rect(BOARD_X - 2, BOARD_Y - 2, BOARD_SIZE * CELL_PX + 4, BOARD_SIZE * CELL_PX + 4, RGB8(50, 60, 90));

    dirty_full_board = 1;
    dirty_cursor = 1;
    dirty_tray = 1;
    dirty_hud = 1;
    dirty_overlay = 0;
}

// ==========================================
// VẼ CỤC BỘ SIÊU NHANH (CHỈ VẼ PHẦN THAY ĐỔI)
// ==========================================
void render_frame() {
    if (dirty_hud) {
        dirty_hud = 0;
        fill_rect(BOARD_X, 5, 130, 12, RGB8(16, 20, 32));

        // Điểm hiện tại
        fill_rect(BOARD_X, 6, 40, 9, RGB8(30, 36, 56));
        draw_number(BOARD_X + 3, 8, score, RGB8(255, 255, 255));

        // Huy hiệu Combo (hiển thị từ x2 trở lên) + 3 chấm đếm lượt ân hạn
        if (combo >= 2) {
            fill_rect(BOARD_X + 43, 6, 41, 9, RGB8(230, 110, 0));
            draw_text_3x5(BOARD_X + 45, 8, "X", RGB8(255, 255, 255));
            draw_number(BOARD_X + 51, 8, combo, RGB8(255, 255, 255));

            // 3 chấm nhỏ bên phải số combo thể hiện số lượt còn lại trước khi reset
            for (int m = 0; m < 3; m++) {
                unsigned short dot_col = (m < combo_moves_left) ? RGB8(255, 240, 80) : RGB8(110, 50, 0);
                fill_rect(BOARD_X + 67 + m * 5, 9, 3, 3, dot_col);
            }
        } else if (combo == 1 && combo_moves_left > 0) {
            // Khi mới ăn 1 lượt, hiện 3 chấm nhỏ màu xanh báo hiệu đang giữ nhịp combo
            fill_rect(BOARD_X + 43, 6, 41, 9, RGB8(26, 38, 58));
            for (int m = 0; m < 3; m++) {
                unsigned short dot_col = (m < combo_moves_left) ? RGB8(0, 220, 255) : RGB8(45, 55, 80);
                fill_rect(BOARD_X + 57 + m * 5, 9, 3, 3, dot_col);
            }
        }

        // Kỷ lục BEST
        fill_rect(BOARD_X + 87, 6, 41, 9, RGB8(30, 36, 56));
        draw_number(BOARD_X + 90, 8, high_score, RGB8(255, 215, 0));
    }

    if (dirty_full_board) {
        dirty_full_board = 0;
        for (int r = 0; r < BOARD_SIZE; r++) {
            for (int c = 0; c < BOARD_SIZE; c++) {
                draw_single_board_cell(c, r);
            }
        }
    } else if (dirty_cursor) {
        const PieceDef* old_p = &PIECES[prev_piece_id];
        for (int r = 0; r < old_p->h; r++) {
            for (int c = 0; c < old_p->w; c++) {
                if (old_p->shape[r][c]) {
                    draw_single_board_cell(prev_cur_x + c, prev_cur_y + r);
                }
            }
        }
    }

    if (dirty_cursor) {
        dirty_cursor = 0;
        if (!is_game_over && !is_paused && !tray[selected_slot].used) {
            int pid = tray[selected_slot].piece_id;
            const PieceDef* p = &PIECES[pid];
            int valid = can_place_piece(pid, cur_x, cur_y);
            unsigned short ghost_col = valid ? darken_ghost_color(BLOCK_COLORS[tray[selected_slot].color]) : RGB8(110, 18, 28);

            for (int r = 0; r < p->h; r++) {
                for (int c = 0; c < p->w; c++) {
                    if (!p->shape[r][c]) continue;
                    int px = BOARD_X + (cur_x + c) * CELL_PX;
                    int py = BOARD_Y + (cur_y + r) * CELL_PX;
                    if (valid) {
                        fill_rect(px + 1, py + 1, CELL_PX - 2, CELL_PX - 2, RGB8(10, 12, 20));
                        fill_rect(px + 2, py + 2, CELL_PX - 4, CELL_PX - 4, ghost_col);
                    } else {
                        fill_rect(px + 1, py + 1, CELL_PX - 2, 2, ghost_col);
                        fill_rect(px + 1, py + CELL_PX - 3, CELL_PX - 2, 2, ghost_col);
                        fill_rect(px + 1, py + 1, 2, CELL_PX - 2, ghost_col);
                        fill_rect(px + CELL_PX - 3, py + 1, 2, CELL_PX - 2, ghost_col);
                    }
                }
            }
            prev_cur_x = cur_x;
            prev_cur_y = cur_y;
            prev_piece_id = pid;
        }
    }

    if (dirty_tray) {
        dirty_tray = 0;
        for (int s = 0; s < 3; s++) {
            int box_y = 14 + s * 46;
            unsigned short border_col = (s == selected_slot && !tray[s].used) ? RGB8(255, 215, 0) : RGB8(45, 52, 78);
            fill_rect(TRAY_X - 4, box_y - 2, 72, 42, border_col);
            fill_rect(TRAY_X - 3, box_y - 1, 70, 40, RGB8(22, 26, 42));

            if (!tray[s].used) {
                const PieceDef* p = &PIECES[tray[s].piece_id];
                int offset_x = TRAY_X + (64 - p->w * TRAY_CELL) / 2;
                int offset_y = box_y + (38 - p->h * TRAY_CELL) / 2;
                for (int r = 0; r < p->h; r++) {
                    for (int c = 0; c < p->w; c++) {
                        if (p->shape[r][c]) {
                            draw_block_3d(offset_x + c * TRAY_CELL, offset_y + r * TRAY_CELL,
                                          TRAY_CELL, BLOCK_COLORS[tray[s].color]);
                        }
                    }
                }
            }
        }
    }

    if (particle_life > 0) {
        particle_life--;
        for (int i = 0; i < 16; i++) {
            int px = particle_x[i];
            int py = particle_y[i];
            if (px >= BOARD_X && px < BOARD_X + BOARD_SIZE * CELL_PX - 3 &&
                py >= BOARD_Y && py < BOARD_Y + BOARD_SIZE * CELL_PX - 3) {
                fill_rect(px, py, 3, 3, BLOCK_COLORS[0]);
            }
            particle_x[i] += particle_vx[i];
            particle_y[i] += particle_vy[i];
            px = particle_x[i];
            py = particle_y[i];
            if (particle_life > 0 &&
                px >= BOARD_X && px < BOARD_X + BOARD_SIZE * CELL_PX - 3 &&
                py >= BOARD_Y && py < BOARD_Y + BOARD_SIZE * CELL_PX - 3) {
                fill_rect(px, py, 3, 3, particle_col[i]);
            }
        }
        if (particle_life == 0) {
            dirty_full_board = 1;
            dirty_cursor = 1;
            if (is_game_over || all_clear_timer > 0) dirty_overlay = 1;
        }
    }

    // Banner chúc mừng "UNBELIEVABLE!" khi xóa sạch bàn cờ 8x8
    if (all_clear_timer > 0 && !is_paused && !is_game_over) {
        if (dirty_overlay) {
            dirty_overlay = 0;
            int bx = BOARD_X + 6, by = BOARD_Y + 46;
            fill_rect(bx, by, 116, 36, RGB8(255, 215, 0));
            fill_rect(bx + 2, by + 2, 112, 32, RGB8(38, 18, 72));
            draw_text_scaled(bx + 7, by + 7, "UNBELIEVABLE!", 2, RGB8(0, 235, 255));
            draw_text_3x5(bx + 26, by + 23, "ALL CLEAR +300", RGB8(255, 215, 0));
        }
    }

    // Bảng tạm dừng PAUSED (bấm B khi đang chơi)
    if (is_paused && dirty_overlay) {
        dirty_overlay = 0;
        int bx = BOARD_X + 18, by = BOARD_Y + 24;
        fill_rect(bx, by, 92, 80, RGB8(0, 200, 255));
        fill_rect(bx + 2, by + 2, 88, 76, RGB8(22, 26, 44));
        draw_text_3x5(bx + 31, by + 9, "PAUSED", RGB8(255, 215, 0));

        const char* labels[3] = { "RESUME", "RESTART", "MENU" };
        for (int i = 0; i < 3; i++) {
            int oy = by + 22 + i * 17;
            unsigned short btn_bg = (pause_option == i) ? RGB8(0, 130, 200) : RGB8(34, 40, 64);
            unsigned short btn_bd = (pause_option == i) ? RGB8(255, 215, 0) : RGB8(52, 60, 88);
            fill_rect(bx + 12, oy, 68, 13, btn_bd);
            fill_rect(bx + 13, oy + 1, 66, 11, btn_bg);
            int tx = bx + 12 + (68 - (i == 0 ? 30 : (i == 1 ? 35 : 20))) / 2;
            draw_text_3x5(tx, oy + 4, labels[i], RGB8(255, 255, 255));
        }
    }

    // Bảng GAME OVER kèm nút RESTART / MENU
    if (is_game_over && dirty_overlay) {
        dirty_overlay = 0;
        int bx = BOARD_X + 14, by = BOARD_Y + 24;
        fill_rect(bx, by, 100, 80, RGB8(220, 30, 50));
        fill_rect(bx + 2, by + 2, 96, 76, RGB8(28, 12, 22));
        draw_text_3x5(bx + 28, by + 9, "GAME OVER", RGB8(255, 80, 90));
        draw_number(bx + 38, by + 20, score, RGB8(255, 215, 0));

        const char* go_labels[2] = { "RESTART", "MENU" };
        for (int i = 0; i < 2; i++) {
            int oy = by + 35 + i * 18;
            unsigned short btn_bg = (gameover_option == i) ? RGB8(190, 40, 65) : RGB8(45, 22, 35);
            unsigned short btn_bd = (gameover_option == i) ? RGB8(255, 215, 0) : RGB8(80, 40, 55);
            fill_rect(bx + 16, oy, 68, 14, btn_bd);
            fill_rect(bx + 17, oy + 1, 66, 12, btn_bg);
            int tx = bx + 16 + (68 - (i == 0 ? 35 : 20)) / 2;
            draw_text_3x5(tx, oy + 4, go_labels[i], RGB8(255, 255, 255));
        }
    }
}

// ==========================================
// VÒNG LẶP CHÍNH
// ==========================================
int main(void) {
    REG_DISPCNT = MODE_3 | BG2_ENABLE;
    init_sound();
    load_sram_data();
    app_state = 1;
    dirty_menu = 1;

    while (1) {
        VBlankIntrWait();
        update_sfx();
        scanKeys();
        unsigned short down = keysDown();
        unsigned short held = keysHeld();

        rng_seed += down * 97 + 13;

        // 1. MÀN HÌNH MENU CHÍNH
        if (app_state == 1) {
            if (dirty_menu) {
                dirty_menu = 0;
                render_menu();
            }
            if (down & (KEY_UP | KEY_DOWN)) {
                menu_option = (menu_option + 1) % 2;
                dirty_menu = 1;
                sfx_move();
            }
            if (down & (KEY_START | KEY_A)) {
                if (menu_option == 0) {
                    sfx_place();
                    app_state = 0;
                    reset_game();
                } else {
                    sfx_switch();
                    app_state = 2;
                    ed_x = 2;
                    ed_y = 2;
                    dirty_editor = 1;
                }
            }
            continue;
        }

        // 2. TRÌNH VẼ CUSTOM BLOCK (5x5)
        if (app_state == 2) {
            if (dirty_editor) {
                dirty_editor = 0;
                render_custom_editor();
            }
            if ((down & KEY_RIGHT) && ed_x < 4) { ed_x++; dirty_editor = 1; sfx_move(); }
            if ((down & KEY_LEFT)  && ed_x > 0) { ed_x--; dirty_editor = 1; sfx_move(); }
            if ((down & KEY_DOWN)  && ed_y < 4) { ed_y++; dirty_editor = 1; sfx_move(); }
            if ((down & KEY_UP)    && ed_y > 0) { ed_y--; dirty_editor = 1; sfx_move(); }

            if (down & KEY_A) {
                custom_grid[ed_y][ed_x] = !custom_grid[ed_y][ed_x];
                rebuild_custom_piece_from_grid();
                dirty_editor = 1;
                sfx_switch();
            }
            if (down & KEY_B) {
                for (int r = 0; r < 5; r++) {
                    for (int c = 0; c < 5; c++) custom_grid[r][c] = 0;
                }
                rebuild_custom_piece_from_grid();
                dirty_editor = 1;
                sfx_error();
            }
            if (down & KEY_START) {
                rebuild_custom_piece_from_grid();
                save_sram_data();
                sfx_place();
                app_state = 1;
                dirty_menu = 1;
            }
            continue;
        }

        // 3. XỬ LÝ TẠM DỪNG (PAUSE MENU KHI BẤM B)
        if (is_paused) {
            if (down & KEY_UP) {
                pause_option = (pause_option + 2) % 3;
                dirty_overlay = 1;
                sfx_move();
            }
            if (down & KEY_DOWN) {
                pause_option = (pause_option + 1) % 3;
                dirty_overlay = 1;
                sfx_move();
            }
            if (down & KEY_B) {
                is_paused = 0;
                dirty_full_board = 1;
                dirty_cursor = 1;
                sfx_switch();
            } else if (down & (KEY_A | KEY_START)) {
                if (pause_option == 0) {
                    is_paused = 0;
                    dirty_full_board = 1;
                    dirty_cursor = 1;
                    sfx_switch();
                } else if (pause_option == 1) {
                    sfx_place();
                    reset_game();
                } else {
                    is_paused = 0;
                    sfx_switch();
                    app_state = 1;
                    dirty_menu = 1;
                    continue;
                }
            }
            if (dirty_full_board || dirty_cursor || dirty_overlay) {
                render_frame();
            }
            continue;
        }

        // 4. XỬ LÝ MÀN HÌNH GAME OVER (CHỌN RESTART HOẶC MENU)
        if (is_game_over) {
            if (down & (KEY_UP | KEY_DOWN)) {
                gameover_option = (gameover_option + 1) % 2;
                dirty_overlay = 1;
                sfx_move();
            }
            if (down & KEY_B) {
                sfx_switch();
                app_state = 1;
                dirty_menu = 1;
                continue;
            }
            if (down & (KEY_START | KEY_A)) {
                if (gameover_option == 0) {
                    sfx_place();
                    reset_game();
                } else {
                    sfx_switch();
                    app_state = 1;
                    dirty_menu = 1;
                    continue;
                }
            }
        } else {
            // Đếm ngược tắt banner "UNBELIEVABLE!" khi hết thời gian
            if (all_clear_timer > 0) {
                all_clear_timer--;
                if (all_clear_timer == 0) {
                    dirty_full_board = 1;
                    dirty_cursor = 1;
                }
            }

            if (down & (KEY_B | KEY_START)) {
                is_paused = 1;
                pause_option = 0;
                all_clear_timer = 0;
                dirty_overlay = 1;
                sfx_switch();
                render_frame();
                continue;
            }

            if (down & (KEY_R | KEY_SELECT)) {
                for (int step = 1; step <= 3; step++) {
                    int next = (selected_slot + step) % 3;
                    if (!tray[next].used) {
                        selected_slot = next;
                        clamp_cursor_to_piece();
                        dirty_cursor = 1;
                        dirty_tray = 1;
                        sfx_switch();
                        break;
                    }
                }
            }
            if (down & KEY_L) {
                for (int step = 1; step <= 3; step++) {
                    int prev = (selected_slot - step + 3) % 3;
                    if (!tray[prev].used) {
                        selected_slot = prev;
                        clamp_cursor_to_piece();
                        dirty_cursor = 1;
                        dirty_tray = 1;
                        sfx_switch();
                        break;
                    }
                }
            }

            const PieceDef* p = &PIECES[tray[selected_slot].piece_id];
            if (down & (KEY_RIGHT | KEY_LEFT | KEY_UP | KEY_DOWN)) {
                int moved = 0;
                if ((down & KEY_RIGHT) && (cur_x + p->w < BOARD_SIZE)) { cur_x++; moved = 1; }
                if ((down & KEY_LEFT)  && (cur_x > 0))                { cur_x--; moved = 1; }
                if ((down & KEY_DOWN)  && (cur_y + p->h < BOARD_SIZE)) { cur_y++; moved = 1; }
                if ((down & KEY_UP)    && (cur_y > 0))                { cur_y--; moved = 1; }
                if (moved) {
                    if (all_clear_timer > 0) {
                        all_clear_timer = 0;
                        dirty_full_board = 1;
                    }
                    dirty_cursor = 1;
                    sfx_move();
                }
                move_cooldown = 8;
            } else if (held & (KEY_RIGHT | KEY_LEFT | KEY_UP | KEY_DOWN)) {
                if (move_cooldown > 0) {
                    move_cooldown--;
                } else {
                    int moved = 0;
                    if ((held & KEY_RIGHT) && (cur_x + p->w < BOARD_SIZE)) { cur_x++; moved = 1; }
                    if ((held & KEY_LEFT)  && (cur_x > 0))                { cur_x--; moved = 1; }
                    if ((held & KEY_DOWN)  && (cur_y + p->h < BOARD_SIZE)) { cur_y++; moved = 1; }
                    if ((held & KEY_UP)    && (cur_y > 0))                { cur_y--; moved = 1; }
                    if (moved) {
                        if (all_clear_timer > 0) {
                            all_clear_timer = 0;
                            dirty_full_board = 1;
                        }
                        dirty_cursor = 1;
                        sfx_move();
                        move_cooldown = 3;
                    }
                }
            } else {
                move_cooldown = 0;
            }

            if (down & KEY_A) {
                if (!tray[selected_slot].used && can_place_piece(tray[selected_slot].piece_id, cur_x, cur_y)) {
                    all_clear_timer = 0;
                    place_and_clear();
                } else {
                    sfx_error();
                }
            }
        }

        if (dirty_hud || dirty_full_board || dirty_cursor || dirty_tray || dirty_overlay || particle_life > 0) {
            render_frame();
        }
    }
    return 0;
}
