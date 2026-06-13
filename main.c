/***************************************************************
 * 8051 Lab 5: ADC, LED PWM, Matrix Display, and Buzzer Music
 * Target MCU : AT89C52 / STC89C52
 * Clock      : 12 MHz
 * Toolchain  : Keil C51
 *
 * Features:
 * - ADC0832 potentiometer sampling mapped to LED PWM brightness.
 * - 8x8 LED matrix scanning with horizontal "HELLO 51" scrolling.
 * - Passive buzzer music driven by Timer1 square-wave output.
 * - Three hardware switches enable each feature independently.
 *
 * Notes:
 * - This file intentionally uses C51-compatible syntax only.
 * - Keep variables declared at the beginning of functions.
 ***************************************************************/

#include <reg52.h>
#include <intrins.h>

typedef unsigned char u8;
typedef unsigned int  u16;
typedef unsigned long u32;

/******************** Pin Map ********************/

/* ADC0832 interface */
sbit ADC_CS  = P3^5;
sbit ADC_CLK = P3^6;
sbit ADC_DIO = P3^7;

/* PWM LED output */
sbit PWM_LED = P1^0;
#define PWM_LED_ACTIVE_HIGH 1

/* Passive buzzer output */
sbit BUZZER = P1^1;

/* Feature enable switches, active low by default */
sbit SW_LED_EN    = P3^2;
sbit SW_MATRIX_EN = P3^3;
sbit SW_MUSIC_EN  = P3^4;
#define SWITCH_ACTIVE_LOW 1

/* 8x8 LED matrix ports */
#define MATRIX_COL_PORT P0
#define MATRIX_ROW_PORT P2

/* Default matrix polarity: active-low rows, active-high columns */
#define MATRIX_ROW_ACTIVE_LOW  1
#define MATRIX_COL_ACTIVE_HIGH 1

/******************** Timing Constants ********************/

/* Timer0 interrupt period: 100 us at 12 MHz in 12T mode */
#define TIMER0_RELOAD_H 0xFF
#define TIMER0_RELOAD_L 0x9C

#define PWM_MAX          100
#define ADC_SAMPLE_MS    50
#define MATRIX_SCROLL_MS 150

#if MATRIX_ROW_ACTIVE_LOW
#define MATRIX_ROW_ALL_OFF 0xFF
#else
#define MATRIX_ROW_ALL_OFF 0x00
#endif

#if MATRIX_COL_ACTIVE_HIGH
#define MATRIX_COL_ALL_OFF 0x00
#else
#define MATRIX_COL_ALL_OFF 0xFF
#endif

/******************** Music Notes ********************/

#define NOTE_C4 262
#define NOTE_D4 294
#define NOTE_E4 330
#define NOTE_F4 349
#define NOTE_G4 392

/******************** Matrix Font Data ********************/

#define MATRIX_MSG_LEN       8
#define MATRIX_CHAR_COLS     6
#define MATRIX_VIRTUAL_COLS  (8 + MATRIX_MSG_LEN * MATRIX_CHAR_COLS + 8)
#define MATRIX_SCROLL_MAX    (MATRIX_VIRTUAL_COLS - 8)

/* 5x7 column font. bit0 maps to the top row. */
u8 code MATRIX_FONT[7][5] = {
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, /* H */
    {0x7F, 0x49, 0x49, 0x49, 0x41}, /* E */
    {0x7F, 0x40, 0x40, 0x40, 0x40}, /* L */
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, /* O */
    {0x00, 0x00, 0x00, 0x00, 0x00}, /* Space */
    {0x4F, 0x49, 0x49, 0x49, 0x31}, /* 5 */
    {0x00, 0x42, 0x7F, 0x40, 0x00}  /* 1 */
};

/* Message: HELLO 51 */
u8 code MATRIX_MESSAGE[MATRIX_MSG_LEN] = {
    0, 1, 2, 2, 3, 4, 5, 6
};

/******************** Buzzer Music Data ********************/

typedef struct
{
    u16 freq;
    u16 time_ms;
} MUSIC_NOTE;

#define MUSIC_COUNT 30

/* Simplified "Ode to Joy". One loop is about 12.8 seconds. */
MUSIC_NOTE code MUSIC_TABLE[MUSIC_COUNT] = {
    {NOTE_E4, 400}, {NOTE_E4, 400}, {NOTE_F4, 400}, {NOTE_G4, 400},
    {NOTE_G4, 400}, {NOTE_F4, 400}, {NOTE_E4, 400}, {NOTE_D4, 400},
    {NOTE_C4, 400}, {NOTE_C4, 400}, {NOTE_D4, 400}, {NOTE_E4, 400},
    {NOTE_E4, 600}, {NOTE_D4, 200}, {NOTE_D4, 800},

    {NOTE_E4, 400}, {NOTE_E4, 400}, {NOTE_F4, 400}, {NOTE_G4, 400},
    {NOTE_G4, 400}, {NOTE_F4, 400}, {NOTE_E4, 400}, {NOTE_D4, 400},
    {NOTE_C4, 400}, {NOTE_C4, 400}, {NOTE_D4, 400}, {NOTE_E4, 400},
    {NOTE_D4, 600}, {NOTE_C4, 200}, {NOTE_C4, 800}
};

/******************** Global State ********************/

volatile u8 pwm_count = 0;
volatile u8 pwm_duty = 0;
volatile u8 led_enable = 0;
volatile u8 matrix_enable = 0;

volatile u8 ms_ticks = 0;
volatile u8 matrix_scan_row = 0;
volatile u8 matrix_frame[8] = {0, 0, 0, 0, 0, 0, 0, 0};

volatile u8 t1_reload_h = 0;
volatile u8 t1_reload_l = 0;

u8 matrix_temp[8];
u16 matrix_scroll_pos = 0;

u8 music_index = 0;
u16 music_left_ms = 0;

/******************** Function Prototypes ********************/

void Timer0_Init(void);
void Timer1_Init(void);
void Switch_Init(void);
u8 Switch_LedOn(void);
u8 Switch_MatrixOn(void);
u8 Switch_MusicOn(void);
void Led_Off(void);
void Matrix_Init(void);
void Matrix_Off(void);
void Matrix_ScanOneRow(void);
void Matrix_BuildFrame(u16 scroll_pos);
u8 Matrix_GetVirtualColumn(u16 vcol);
u8 ADC0832_Read(u8 ch);
void Buzzer_SetFrequency(u16 freq);
void Music_Stop(void);
void Music_Init(void);
void Music_PlayIndex(u8 index);
void Music_Task1ms(void);
void Task_1ms(void);

/******************** ADC0832 Driver ********************/

u8 ADC0832_Read(u8 ch)
{
    u8 i;
    u8 dat;

    dat = 0;
    ch &= 0x01;

    ADC_CS = 1;
    ADC_CLK = 0;
    ADC_CS = 0;

    /* Start bit */
    ADC_DIO = 1;
    ADC_CLK = 1;
    _nop_();
    ADC_CLK = 0;

    /* Single-ended input mode */
    ADC_DIO = 1;
    ADC_CLK = 1;
    _nop_();
    ADC_CLK = 0;

    /* Channel select: ch=0 for CH0, ch=1 for CH1 */
    ADC_DIO = ch;
    ADC_CLK = 1;
    _nop_();
    ADC_CLK = 0;

    /* Release DIO before reading data */
    ADC_DIO = 1;

    /* ADC0832 outputs one null bit before the 8 valid bits. */
    ADC_CLK = 1;
    _nop_();
    ADC_CLK = 0;
    _nop_();

    /* Read 8 valid bits, MSB first. */
    for(i = 0; i < 8; i++)
    {
        ADC_CLK = 1;
        _nop_();

        dat <<= 1;
        if(ADC_DIO)
        {
            dat |= 0x01;
        }

        ADC_CLK = 0;
        _nop_();
    }

    ADC_CS = 1;

    return dat;
}

/******************** Switches and Outputs ********************/

void Switch_Init(void)
{
    SW_LED_EN = 1;
    SW_MATRIX_EN = 1;
    SW_MUSIC_EN = 1;
}

u8 Switch_LedOn(void)
{
#if SWITCH_ACTIVE_LOW
    if(SW_LED_EN == 0)
#else
    if(SW_LED_EN != 0)
#endif
    {
        return 1;
    }

    return 0;
}

u8 Switch_MatrixOn(void)
{
#if SWITCH_ACTIVE_LOW
    if(SW_MATRIX_EN == 0)
#else
    if(SW_MATRIX_EN != 0)
#endif
    {
        return 1;
    }

    return 0;
}

u8 Switch_MusicOn(void)
{
#if SWITCH_ACTIVE_LOW
    if(SW_MUSIC_EN == 0)
#else
    if(SW_MUSIC_EN != 0)
#endif
    {
        return 1;
    }

    return 0;
}

void Led_Off(void)
{
#if PWM_LED_ACTIVE_HIGH
    PWM_LED = 0;
#else
    PWM_LED = 1;
#endif
}

/******************** Matrix Display ********************/

void Matrix_Init(void)
{
    Matrix_Off();
    Matrix_BuildFrame(0);
}

void Matrix_Off(void)
{
    MATRIX_ROW_PORT = MATRIX_ROW_ALL_OFF;
    MATRIX_COL_PORT = MATRIX_COL_ALL_OFF;
}

u8 Matrix_GetVirtualColumn(u16 vcol)
{
    u8 ch_index;
    u8 col_index;
    u8 font_index;

    if(vcol < 8)
    {
        return 0x00;
    }

    vcol -= 8;
    if(vcol >= (MATRIX_MSG_LEN * MATRIX_CHAR_COLS))
    {
        return 0x00;
    }

    ch_index = (u8)(vcol / MATRIX_CHAR_COLS);
    col_index = (u8)(vcol % MATRIX_CHAR_COLS);

    if(col_index >= 5)
    {
        return 0x00;
    }

    font_index = MATRIX_MESSAGE[ch_index];
    return MATRIX_FONT[font_index][col_index];
}

void Matrix_BuildFrame(u16 scroll_pos)
{
    u8 row;
    u8 col;
    u8 col_data;
    u8 row_data;
    u8 old_ea;

    for(row = 0; row < 8; row++)
    {
        row_data = 0x00;

        for(col = 0; col < 8; col++)
        {
            col_data = Matrix_GetVirtualColumn(scroll_pos + col);

            if(col_data & (0x01 << row))
            {
                row_data |= (0x01 << col);
            }
        }

        matrix_temp[row] = row_data;
    }

    old_ea = EA;
    EA = 0;
    for(row = 0; row < 8; row++)
    {
        matrix_frame[row] = matrix_temp[row];
    }
    if(old_ea != 0)
    {
        EA = 1;
    }
    else
    {
        EA = 0;
    }
}

void Matrix_ScanOneRow(void)
{
    u8 row_mask;
    u8 col_data;

    MATRIX_ROW_PORT = MATRIX_ROW_ALL_OFF;

    col_data = matrix_frame[matrix_scan_row];

#if MATRIX_COL_ACTIVE_HIGH
    MATRIX_COL_PORT = col_data;
#else
    MATRIX_COL_PORT = ~col_data;
#endif

    row_mask = (0x01 << matrix_scan_row);

#if MATRIX_ROW_ACTIVE_LOW
    MATRIX_ROW_PORT = ~row_mask;
#else
    MATRIX_ROW_PORT = row_mask;
#endif

    matrix_scan_row++;
    if(matrix_scan_row >= 8)
    {
        matrix_scan_row = 0;
    }
}

/******************** Buzzer Music ********************/

void Buzzer_SetFrequency(u16 freq)
{
    u32 half_count;
    u16 reload;

    if(freq == 0)
    {
        TR1 = 0;
        BUZZER = 0;
        return;
    }

    half_count = 1000000UL / ((u32)freq * 2UL);
    reload = (u16)(65536UL - half_count);

    TR1 = 0;
    t1_reload_h = (u8)(reload >> 8);
    t1_reload_l = (u8)(reload & 0xFF);
    TH1 = t1_reload_h;
    TL1 = t1_reload_l;
    BUZZER = 0;
    TR1 = 1;
}

void Music_PlayIndex(u8 index)
{
    music_index = index;
    music_left_ms = MUSIC_TABLE[index].time_ms;
    Buzzer_SetFrequency(MUSIC_TABLE[index].freq);
}

void Music_Stop(void)
{
    TR1 = 0;
    BUZZER = 0;
    music_index = 0;
    music_left_ms = 0;
}

void Music_Init(void)
{
    Music_Stop();
}

void Music_Task1ms(void)
{
    if(music_left_ms > 0)
    {
        music_left_ms--;
    }

    if(music_left_ms == 0)
    {
        music_index++;
        if(music_index >= MUSIC_COUNT)
        {
            music_index = 0;
        }

        Music_PlayIndex(music_index);
    }
}

/******************** Timers ********************/

void Timer0_Init(void)
{
    TMOD &= 0xF0;
    TMOD |= 0x01;

    TH0 = TIMER0_RELOAD_H;
    TL0 = TIMER0_RELOAD_L;

    ET0 = 1;
    TR0 = 1;
}

void Timer1_Init(void)
{
    TMOD &= 0x0F;
    TMOD |= 0x10;

    TH1 = 0;
    TL1 = 0;

    ET1 = 1;
    TR1 = 0;
}

void Timer0_ISR(void) interrupt 1
{
    static u8 div_1ms = 0;

    TH0 = TIMER0_RELOAD_H;
    TL0 = TIMER0_RELOAD_L;

    pwm_count++;
    if(pwm_count >= PWM_MAX)
    {
        pwm_count = 0;
    }

    if((led_enable != 0) && (pwm_count < pwm_duty))
    {
#if PWM_LED_ACTIVE_HIGH
        PWM_LED = 1;
#else
        PWM_LED = 0;
#endif
    }
    else
    {
        Led_Off();
    }

    div_1ms++;
    if(div_1ms >= 10)
    {
        div_1ms = 0;

        if(matrix_enable != 0)
        {
            Matrix_ScanOneRow();
        }
        else
        {
            Matrix_Off();
        }

        if(ms_ticks < 250)
        {
            ms_ticks++;
        }
    }
}

void Timer1_ISR(void) interrupt 3
{
    TH1 = t1_reload_h;
    TL1 = t1_reload_l;

    BUZZER = !BUZZER;
}

/******************** 1 ms Application Task ********************/

void Task_1ms(void)
{
    static u16 adc_cnt = 0;
    static u16 scroll_cnt = 0;
    static u8 last_matrix_on = 0;
    static u8 last_music_on = 0;
    u8 adc_value;
    u8 led_on;
    u8 matrix_on;
    u8 music_on;

    led_on = Switch_LedOn();
    matrix_on = Switch_MatrixOn();
    music_on = Switch_MusicOn();

    led_enable = led_on;
    matrix_enable = matrix_on;

    if(led_on != 0)
    {
        adc_cnt++;
        if(adc_cnt >= ADC_SAMPLE_MS)
        {
            adc_cnt = 0;
            adc_value = ADC0832_Read(0);
            pwm_duty = (u8)(((u16)adc_value * PWM_MAX + 127) / 255);
        }
    }
    else
    {
        adc_cnt = 0;
        pwm_duty = 0;
        Led_Off();
    }

    if(matrix_on != last_matrix_on)
    {
        scroll_cnt = 0;
        matrix_scroll_pos = 0;

        if(matrix_on != 0)
        {
            Matrix_BuildFrame(0);
        }
        else
        {
            Matrix_Off();
        }

        last_matrix_on = matrix_on;
    }

    if(matrix_on != 0)
    {
        scroll_cnt++;
        if(scroll_cnt >= MATRIX_SCROLL_MS)
        {
            scroll_cnt = 0;

            matrix_scroll_pos++;
            if(matrix_scroll_pos >= MATRIX_SCROLL_MAX)
            {
                matrix_scroll_pos = 0;
            }

            Matrix_BuildFrame(matrix_scroll_pos);
        }
    }
    else
    {
        scroll_cnt = 0;
    }

    if(music_on != last_music_on)
    {
        if(music_on != 0)
        {
            Music_PlayIndex(0);
        }
        else
        {
            Music_Stop();
        }

        last_music_on = music_on;
    }

    if(music_on != 0)
    {
        Music_Task1ms();
    }
}

/******************** Main Entry ********************/

void main(void)
{
    u8 local_ticks;

    ADC_CS = 1;
    ADC_CLK = 0;
    ADC_DIO = 1;

    Switch_Init();
    Led_Off();
    BUZZER = 0;
    led_enable = 0;
    matrix_enable = 0;
    pwm_duty = 0;

    Matrix_Init();
    Timer0_Init();
    Timer1_Init();
    Music_Init();

    EA = 1;

    while(1)
    {
        local_ticks = 0;

        EA = 0;
        if(ms_ticks > 0)
        {
            ms_ticks--;
            local_ticks = 1;
        }
        EA = 1;

        if(local_ticks != 0)
        {
            Task_1ms();
        }
    }
}
