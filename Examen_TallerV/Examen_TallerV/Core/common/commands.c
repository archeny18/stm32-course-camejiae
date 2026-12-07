//Aquí se decide qué hace cada comando. El parser ya dijo cuál comando es y cuáles son sus
//argumentos, y este archivo revisa que los argumentos estén bien, hace la acción y escribe
//la respuesta. El hardware se maneja pidiéndoselo a los módulos (ds1307, mpu, rgb), y
//solo el MCO1 se cambia aquí directamente con la HAL.
//------------------------------------------------------------------------------------

#include <stdio.h>          //Permite utilizar snprintf() para escribir las respuestas.
#include <stdlib.h>         //Permite utilizar strtol() para convertir texto en número.
#include <string.h>         //Permite utilizar strcmp() para comparar palabras.
#include "stm32f4xx_hal.h"  //HAL_RCC_MCOConfig() y los registros del RCC.
#include "commands.h"       //El prototipo de commands_execute().
#include "uart.h"           //uart_print() para responder.
#include "ds1307.h"         //Hora y fecha del RTC.
#include "mpu.h"            //Captura del acelerómetro.
#include "rgb.h"            //Color y velocidad del LED RGB.
#include "app.h"            //La variable pantalla del OLED.

//El texto que imprime el comando help: cada comando con sus argumentos y qué hace
static const char help_text[] =
    "help                     esta lista\r\n"
    "mco <hsi|lse|pll>        fuente del MCO1 (PA8)\r\n"
    "mcopre <1-5>             prescaler del MCO1\r\n"
    "settime <hh> <mm> <ss>   pone la hora del RTC\r\n"
    "time                     lee la hora del RTC\r\n"
    "setdate <dd> <mm> <aa>   pone la fecha del RTC\r\n"
    "date                     lee la fecha del RTC\r\n"
    "captura                  toma 512 muestras del MPU-6050 a 1 kHz\r\n"
    "datos                    imprime la captura (X Y Z)\r\n"
    "acel                     aceleracion actual X Y Z en g\r\n"
    "color <r> <g> <b>        color del LED RGB, 0-255 cada uno\r\n"
    "vel <500-5000>           duracion de una respiracion del LED en ms\r\n"
    "pantalla <1-3>           OLED: 1 hora, 2 LED RGB, 3 pelotita\r\n";

//Los valores de RCC_MCODIV_x en el orden del número que se escribe (1 a 5)
static const uint32_t mco_div[5] = {RCC_MCODIV_1, RCC_MCODIV_2, RCC_MCODIV_3, RCC_MCODIV_4, RCC_MCODIV_5};

static bool leer_numero(const char *texto, long min, long max, long *valor);  //prototipo de la función que convierte y revisa un argumento
static uint8_t dias_del_mes(uint8_t mes, uint8_t anio);                      //prototipo de la función que dice cuántos días tiene un mes

//Ejecuta un comando ya separado e imprime la respuesta. Con el enum y el switch cada caso es directo.
void commands_execute(const cmd_t *cmd)
{
    char txt[64];           //aquí se arma cada respuesta
    long a, b, c;           //los argumentos ya convertidos a número
    uint8_t h, m, s;        //valores leídos del RTC

    if (cmd->too_many_args) {
        uart_print("error: demasiados argumentos\r\n");
        return;
    }

    switch (cmd->id) {
    case CMD_HELP:
        uart_print(help_text);
        break;

    case CMD_MCO:      //cambia la fuente; el prescaler se lee de RCC_CFGR (bits MCO1PRE) para no cambiarlo
        if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "hsi") == 0)) {
            HAL_RCC_MCOConfig(RCC_MCO1, RCC_MCO1SOURCE_HSI, RCC->CFGR & RCC_CFGR_MCO1PRE);     //RCC_CFGR: MCO1 = 00
        } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "lse") == 0)) {
            HAL_RCC_MCOConfig(RCC_MCO1, RCC_MCO1SOURCE_LSE, RCC->CFGR & RCC_CFGR_MCO1PRE);     //RCC_CFGR: MCO1 = 01
        } else if ((cmd->argc == 1U) && (strcmp(cmd->argv[0], "pll") == 0)) {
            HAL_RCC_MCOConfig(RCC_MCO1, RCC_MCO1SOURCE_PLLCLK, RCC->CFGR & RCC_CFGR_MCO1PRE);  //RCC_CFGR: MCO1 = 11
        } else {
            uart_print("uso: mco <hsi|lse|pll>\r\n");
            break;
        }
        uart_print("ok\r\n");
        break;

    case CMD_MCOPRE:   //cambia el prescaler; la fuente se lee de RCC_CFGR (bits MCO1) para no cambiarla
        if ((cmd->argc != 1U) || !leer_numero(cmd->argv[0], 1, 5, &a)) {
            uart_print("uso: mcopre <1-5>\r\n");
        } else {
            HAL_RCC_MCOConfig(RCC_MCO1, RCC->CFGR & RCC_CFGR_MCO1, mco_div[a - 1]);   //RCC_CFGR: MCO1PRE
            uart_print("ok\r\n");
        }
        break;

    case CMD_SETTIME:
        if ((cmd->argc != 3U) || !leer_numero(cmd->argv[0], 0, 23, &a) ||
            !leer_numero(cmd->argv[1], 0, 59, &b) || !leer_numero(cmd->argv[2], 0, 59, &c)) {
            uart_print("uso: settime <hh 0-23> <mm 0-59> <ss 0-59>\r\n");
        } else if (ds1307_set_time((uint8_t)a, (uint8_t)b, (uint8_t)c) != HAL_OK) {
            uart_print("error: el RTC no responde\r\n");
        } else {
            uart_print("ok\r\n");
        }
        break;

    case CMD_TIME:
        if (ds1307_get_time(&h, &m, &s) != HAL_OK) {
            uart_print("error: el RTC no responde\r\n");
        } else {
            (void)snprintf(txt, sizeof txt, "hora %02u:%02u:%02u\r\n", h, m, s);
            uart_print(txt);
        }
        break;

    case CMD_SETDATE:
        if ((cmd->argc != 3U) || !leer_numero(cmd->argv[0], 1, 31, &a) ||
            !leer_numero(cmd->argv[1], 1, 12, &b) || !leer_numero(cmd->argv[2], 0, 99, &c)) {
            uart_print("uso: setdate <dd 1-31> <mm 1-12> <aa 0-99>\r\n");
        } else if (a > dias_del_mes((uint8_t)b, (uint8_t)c)) {   //por ejemplo 31/04 o 29/02/26
            (void)snprintf(txt, sizeof txt, "error: ese mes solo tiene %u dias\r\n",
                           dias_del_mes((uint8_t)b, (uint8_t)c));
            uart_print(txt);
        } else if (ds1307_set_date((uint8_t)a, (uint8_t)b, (uint8_t)c) != HAL_OK) {
            uart_print("error: el RTC no responde\r\n");
        } else {
            uart_print("ok\r\n");
        }
        break;

    case CMD_DATE:
        if (ds1307_get_date(&h, &m, &s) != HAL_OK) {    //aquí h = día, m = mes, s = año
            uart_print("error: el RTC no responde\r\n");
        } else {
            (void)snprintf(txt, sizeof txt, "fecha %02u/%02u/%02u\r\n", h, m, s);
            uart_print(txt);
        }
        break;

    case CMD_CAPTURA:  //la captura la hace HAL_I2C_MemRxCpltCallback() en mpu.c; aquí solo se pone en cero el contador
        if (!mpu_vivo) {
            uart_print("error: el MPU-6050 no manda datos (revise sus cables)\r\n");
            break;
        }
        mpu_n = 0U;
        uart_print("ok: capturando 512 muestras (0.5 s), luego escriba datos\r\n");
        break;

    case CMD_DATOS:
        if (mpu_n == MPU_SIN_CAPTURA) {        //antes los arreglos en cero salían como si fueran una captura
            uart_print("error: no hay captura, escriba captura primero\r\n");
            break;
        }
        if ((mpu_n < MPU_N) && !mpu_vivo) {   //la captura se quedó a medias porque el MPU dejó de mandar datos
            uart_print("error: el MPU-6050 no manda datos (revise sus cables)\r\n");
            break;
        }
        if (mpu_n < MPU_N) {
            uart_print("error: la captura no ha terminado\r\n");
            break;
        }
        (void)snprintf(txt, sizeof txt, "fs %u Hz, %u muestras, +-2 g (%d = 1 g)\r\nn X Y Z\r\n",
                       MPU_FS, MPU_N, MPU_1G);
        uart_print(txt);
        for (uint32_t i = 0U; i < MPU_N; i++) {
            (void)snprintf(txt, sizeof txt, "%lu %d %d %d\r\n", (unsigned long)i, mpu_x[i], mpu_y[i], mpu_z[i]);
            uart_print(txt);
        }
        break;

    case CMD_ACEL:     //la última muestra del MPU (la deja HAL_I2C_MemRxCpltCallback() en mpu.c), pasada a g
        if (!mpu_vivo) {   //sin muestras nuevas, mpu_ax/ay/az serían viejos (o 0)
            uart_print("error: el MPU-6050 no manda datos (revise sus cables)\r\n");
            break;
        }
        (void)snprintf(txt, sizeof txt, "x %+.2f  y %+.2f  z %+.2f g\r\n",
                       (double)mpu_ax / MPU_1G, (double)mpu_ay / MPU_1G, (double)mpu_az / MPU_1G);
        uart_print(txt);
        break;

    case CMD_COLOR:
        if ((cmd->argc != 3U) || !leer_numero(cmd->argv[0], 0, 255, &a) ||
            !leer_numero(cmd->argv[1], 0, 255, &b) || !leer_numero(cmd->argv[2], 0, 255, &c)) {
            uart_print("uso: color <r 0-255> <g 0-255> <b 0-255>\r\n");
        } else {
            rgb_color((uint32_t)a, (uint32_t)b, (uint32_t)c);
            uart_print("ok\r\n");
        }
        break;

    case CMD_VEL:
        if ((cmd->argc != 1U) || !leer_numero(cmd->argv[0], RGB_MS_MIN, RGB_MS_MAX, &a)) {
            uart_print("uso: vel <500-5000> (ms por respiracion)\r\n");
        } else {
            b = (long)rgb_velocidad((uint32_t)a);   //redondea a 10 ms y deja la duración real en rgb_ms
            (void)snprintf(txt, sizeof txt, "ok: %lu ms por respiracion (TIM3_PSC = %ld)\r\n",
                           (unsigned long)rgb_ms, b);
            uart_print(txt);
        }
        break;

    case CMD_PANTALLA:
        if ((cmd->argc != 1U) || !leer_numero(cmd->argv[0], 1, 3, &a)) {
            uart_print("uso: pantalla <1-3>\r\n");
        } else {
            pantalla = (uint32_t)(a - 1);   //el usuario cuenta desde 1, el código desde 0
            uart_print("ok\r\n");
        }
        break;

    case CMD_UNKNOWN:
    default:           //por partes: con snprintf en txt[64] un nombre largo cortaba el mensaje y su \r\n
        uart_print("error: comando '");
        uart_print(cmd->name);
        uart_print("' desconocido (escriba help)\r\n");
        break;
    }
}

//Convierte un texto a número y revisa que quede entre min y max.
//Devuelve false si no es un número entero o si está fuera del rango.
static bool leer_numero(const char *texto, long min, long max, long *valor)
{
    char *fin = NULL;     //strtol deja aquí la posición donde dejó de leer

    *valor = strtol(texto, &fin, 10);   //convierte el texto a número en base 10
    return (fin != texto) && (*fin == '\0') && (*valor >= min) && (*valor <= max);
}

//Devuelve cuántos días tiene el mes (1 a 12) en el año aa (00 a 99, o sea 2000 a 2099).
//En ese rango todo año divisible por 4 es bisiesto, la misma regla que usa el DS1307.
static uint8_t dias_del_mes(uint8_t mes, uint8_t anio)
{
    static const uint8_t dias[12] = {31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U};

    if ((mes == 2U) && ((anio % 4U) == 0U)) {
        return 29U;                     //febrero de un año bisiesto
    }
    return dias[mes - 1U];
}
