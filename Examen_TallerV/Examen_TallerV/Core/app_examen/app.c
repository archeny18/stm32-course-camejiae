//Esta es la aplicación del examen. Aquí solo se arranca cada módulo, y en el bucle se atiende
//la UART, se revisa que el MPU siga mandando datos y se refresca el OLED.
//El comando "pantalla" elige qué se muestra en el OLED:
//  1: hora y fecha del RTC      2: color y velocidad del LED RGB      3: pelotita

//La pelotita se mueve con el acelerómetro, como una canica dentro de un marco.
//------------------------------------------------------------------------------------

#include <stdbool.h>        //Permite usar el tipo bool (true/false), para mpu_vivo.
#include <stdio.h>          //Permite utilizar snprintf() para armar los textos del OLED.
#include "stm32f4xx_hal.h"  //Funciones HAL, como HAL_GetTick() para medir el tiempo.
#include "app.h"            //Declaraciones de app_init(), app_loop() y la variable pantalla.
#include "uart.h"           //USART2 con DMA y los comandos.
#include "i2c.h"            //Buses I2C1 (RTC y OLED) e I2C2 (MPU).
#include "ds1307.h"         //Hora y fecha del RTC.
#include "oled.h"           //La pantalla OLED.
#include "mpu.h"            //El acelerómetro.
#include "rgb.h"            //El LED RGB.

#define OLED_REFRESH_MS   30U     //cada cuánto se redibuja el OLED: ~33 cuadros por segundo (oled_update solo manda lo que cambió)
#define MPU_REVISION_MS   200U    //cada cuánto se revisa que sigan llegando muestras del MPU
#define MPU_REINTENTO_MS  1000U   //si el MPU no responde se reintenta cada segundo (reiniciarlo deja quieto el bucle ~30 ms)
#define MARCO_ALTO        56U     //el marco de la pelotita ocupa las filas 0 a 55; abajo queda la fila de texto 7 (y de 56 a 63)
#define PELOTA            5U      //la pelotita es un cuadrito de 5 x 5 pixeles
#define PELOTA_G          1000.0f //con 1 g en el plano de la pantalla la pelotita acelera 1000 pixeles/s²
#define PELOTA_FRENO      1.5f    //fricción: cada segundo resta 1.5 veces la velocidad (sola se detiene en ~1 s)
#define PELOTA_REBOTE     0.5f    //al chocar con el borde se devuelve con la mitad de la velocidad
#define PELOTA_DT_MAX     0.1f    //si un cuadro llega tarde no se avanza más de 0.1 s, para que no salte

uint32_t pantalla = 0U;           //la pantalla que se muestra (0, 1 o 2), la cambia el comando "pantalla"

bool mpu_vivo = false;            //true si en la última revisión estaban llegando muestras del MPU (lo leen los comandos)

//prototipos de las funciones privadas
static void pantalla_dibujar(void);
static void pelotita(void);

//Se ejecuta una sola vez al inicio, después del reloj y del heartbeat (ver main.c).
//Arranca cada módulo en orden, avisa por la UART si el MPU o el RTC tienen algún problema
//y al final muestra el banner con el prompt "> ".
void app_init(void)
{
    uart_init();       //USART2 + DMA (pregunta 3)
    i2c1_init();       //bus I2C1 para el RTC y el OLED (preguntas 4 y 8)
    if (mpu_init() != HAL_OK) {   //I2C2 + MPU-6050 + EXTI1 (pregunta 6)
        uart_print("\r\nerror: el MPU-6050 no responde");
    }
    oled_init();       //la pantalla (pregunta 8), va en el I2C1, que ya quedó listo
    rgb_init();        //TIM3 PWM + DMA1 Stream2 en ráfaga (pregunta 7)
    if (ds1307_init()) {          //solo lee el RTC (y lo arranca si estaba detenido); la hora no se escribe aquí
        uart_print("\r\nRTC detenido: configure la hora");
    }
    uart_print("\r\nExamen Taller V - escriba help\r\n> ");
}

//El bucle principal: atiende la UART en cada vuelta, revisa el MPU cada 200 ms y redibuja
//el OLED cada 30 ms. Antes de cada redibujo revisa además que el bus I2C1 no esté trabado.
void app_loop(void)
{
    static uint32_t ultimo_refresh = 0U;          //al ser static guardan su valor entre una llamada y otra
    static uint32_t ultima_revision = 0U;         //HAL_GetTick() de la última revisión del MPU
    static uint32_t espera = MPU_REVISION_MS;     //cuánto falta para la próxima revisión (200 ms o 1 s)
    static uint32_t muestras_antes = 0U;          //mpu_muestras en la revisión anterior

    //1. Atender la UART: líneas recibidas, comandos y texto por enviar
    uart_loop();

    //2. Revisar que sigan llegando muestras del MPU, y si no, volver a arrancarlo
    if ((HAL_GetTick() - ultima_revision) >= espera) {   //en 200 ms debieron llegar 200 muestras
        ultima_revision = HAL_GetTick();
        mpu_vivo = (mpu_muestras != muestras_antes);
        if (mpu_vivo) {
            espera = MPU_REVISION_MS;
        } else if (mpu_init() == HAL_OK) {   //no llegó ninguna: liberar el bus I2C2 y configurar el MPU otra vez
            espera = MPU_REVISION_MS;
        } else {
            espera = MPU_REINTENTO_MS;       //no responde: reintentar más despacio para no frenar la pantalla
        }
        muestras_antes = mpu_muestras;
    }

    //3. Redibujar el OLED cada 30 ms
    if ((HAL_GetTick() - ultimo_refresh) >= OLED_REFRESH_MS) {
        ultimo_refresh = HAL_GetTick();
        if (__HAL_I2C_GET_FLAG(&hi2c1, I2C_FLAG_BUSY)) {   //I2C_SR2: BUSY sin ninguna transferencia en curso = bus trabado
            i2c1_init();                                   //liberar el bus (9 pulsos + STOP) y reiniciar el I2C1
        }
        pantalla_dibujar();
    }
}

//---- Pantallas del OLED (128 de ancho por 64 de alto, 8 filas de 21 letras) ---------

//Dibuja la pantalla actual en el buffer y lo manda al OLED. Se dibuja todo desde cero en
//cada cuadro, y oled_update() se encarga de mandar solo lo que cambió.
static void pantalla_dibujar(void)
{
    char txt[24];        //una fila de texto son 21 letras como máximo

    oled_clear();        //se empieza con el buffer en negro

    if (pantalla == 0U) {            //1. hora y fecha del RTC
        uint8_t h = 0U, m = 0U, s = 0U, d = 0U, mes = 0U, a = 0U;   //si el RTC no responde se muestran en 0

        (void)ds1307_get_time(&h, &m, &s);
        (void)ds1307_get_date(&d, &mes, &a);
        oled_text(0U, 1U, "HORA");
        (void)snprintf(txt, sizeof txt, "%02u:%02u:%02u", h, m, s);
        oled_text(48U, 1U, txt);     //x = 48: 8 letras x 6 px, llega hasta x = 95
        oled_text(0U, 4U, "FECHA");
        (void)snprintf(txt, sizeof txt, "%02u/%02u/%02u", d, mes, a);   //día/mes/año
        oled_text(48U, 4U, txt);

    } else if (pantalla == 1U) {     //2. color y velocidad del LED RGB
        oled_text(0U, 1U, "LED RGB");
        (void)snprintf(txt, sizeof txt, "R %3lu G %3lu B %3lu",   //17 letras: 102 px
                       (unsigned long)rgb_r, (unsigned long)rgb_g, (unsigned long)rgb_b);
        oled_text(0U, 3U, txt);
        (void)snprintf(txt, sizeof txt, "RESP %lu MS", (unsigned long)rgb_ms);   //duración de una respiración
        oled_text(0U, 5U, txt);

    } else {                         //3. pelotita
        pelotita();
    }

    oled_update();       //manda al OLED solo lo que cambió
}

//La pelotita se comporta como una canica dentro de un marco: la gravedad la acelera, la fricción
//la frena y en los bordes rebota perdiendo velocidad. Se llama una vez por cuadro (cada ~30 ms)
//y avanza según el tiempo real que pasó (dt), así la velocidad no depende de cuánto tarde el OLED.
//Se usan solo las dos aceleraciones del plano de la pantalla (X y Y del MPU, que está paralelo
//a la OLED), así funciona igual con la board acostada que parada. El eje Z no se usa.
//Si el MPU dejó de mandar datos, la pelotita se queda quieta y abajo sale "MPU SIN DATOS".
static void pelotita(void)
{
    static float px = 61.0f, py = 25.0f;   //posición (esquina de arriba a la izquierda), en pixeles: arranca en el centro
    static float vx = 0.0f,  vy = 0.0f;    //velocidad, en pixeles por segundo
    static uint32_t antes = 0U;            //HAL_GetTick() del cuadro anterior
    uint32_t ahora = HAL_GetTick();
    float dt = (float)(ahora - antes) / 1000.0f;             //segundos desde el cuadro anterior
    const float x_max = (float)(OLED_ANCHO - 1U - PELOTA);   //122: la pelotita llega hasta 126 y el borde es 127
    const float y_max = (float)(MARCO_ALTO - 1U - PELOTA);   //50: llega hasta 54 y el borde es 55
    float ax_mpu = (float)mpu_ax / (float)MPU_1G;            //lo que marca el MPU, en g
    float ay_mpu = (float)mpu_ay / (float)MPU_1G;
    char txt[24];                                            //la fila de texto de abajo

    //Relación entre los ejes del MPU y los de la pantalla (vista con los pines de la OLED arriba).
    //Es el ÚNICO lugar que hay que tocar: si la pelota va al revés, cambiar el signo; si se mueve
    //por el eje equivocado, intercambiar ax_mpu y ay_mpu. Se confirma con el comando acel.
    //El acelerómetro marca +1 g en el eje que apunta hacia ARRIBA y la canica va hacia abajo, así
    //que cada eje entra con el signo contrario a la dirección hacia donde apunta. Calibración (acel):
    //  borde derecho abajo -> y = +0.99: el +Y del MPU apunta a la IZQUIERDA de la pantalla
    //  borde de abajo abajo -> x = +1.06: el +X del MPU apunta hacia ARRIBA de la pantalla
    float bola_ax = ay_mpu;    //aceleración de la pelota hacia la derecha de la pantalla, en g
    float bola_ay = ax_mpu;    //aceleración de la pelota hacia abajo de la pantalla, en g

    //1. Física: la gravedad y la fricción cambian la velocidad, y la velocidad cambia la posición
    antes = ahora;
    if (dt > PELOTA_DT_MAX) {          //al entrar a la pantalla 3 o si un cuadro se demoró
        dt = PELOTA_DT_MAX;
    }
    if (mpu_vivo) {
        vx += ((PELOTA_G * bola_ax) - (PELOTA_FRENO * vx)) * dt;   //dv = (gravedad - fricción) x dt
        vy += ((PELOTA_G * bola_ay) - (PELOTA_FRENO * vy)) * dt;
    } else {
        vx = 0.0f;                     //sin datos del MPU no se sabe hacia dónde caer: quieta
        vy = 0.0f;
    }
    px += vx * dt;                     //dx = v x dt
    py += vy * dt;

    //2. Rebote contra cada borde del marco: se queda en el borde y vuelve con la mitad de la velocidad
    if (px < 1.0f) {
        px = 1.0f;
        vx = -vx * PELOTA_REBOTE;
    }
    if (px > x_max) {
        px = x_max;
        vx = -vx * PELOTA_REBOTE;
    }
    if (py < 1.0f) {
        py = 1.0f;
        vy = -vy * PELOTA_REBOTE;
    }
    if (py > y_max) {
        py = y_max;
        vy = -vy * PELOTA_REBOTE;
    }

    //3. Dibujar el marco y la pelotita
    for (uint32_t i = 0U; i < OLED_ANCHO; i++) {      //bordes de arriba y de abajo del marco
        oled_pixel(i, 0U);
        oled_pixel(i, MARCO_ALTO - 1U);
    }
    for (uint32_t i = 0U; i < MARCO_ALTO; i++) {      //bordes izquierdo y derecho
        oled_pixel(0U, i);
        oled_pixel(OLED_ANCHO - 1U, i);
    }
    for (uint32_t i = 0U; i < PELOTA; i++) {          //la pelotita
        for (uint32_t j = 0U; j < PELOTA; j++) {
            oled_pixel((uint32_t)px + i, (uint32_t)py + j);
        }
    }

    //4. Debajo del marco, lo que marca el MPU o el aviso de que no hay datos
    if (mpu_vivo) {
        (void)snprintf(txt, sizeof txt, "X:%6d Y:%6d", mpu_ax, mpu_ay);   //lo que marca el MPU (16384 = 1 g), debajo del marco
        oled_text(0U, 7U, txt);
    } else {
        oled_text(0U, 7U, "MPU SIN DATOS");
    }
}
