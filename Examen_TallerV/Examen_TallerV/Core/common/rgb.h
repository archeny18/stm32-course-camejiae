//Este archivo es la interfaz del LED RGB de ánodo común (pregunta 7), que "respira" movido por
//DMA sin usar la CPU. R = PA6 (TIM3_CH1), G = PC8 (TIM3_CH3), B = PC9 (TIM3_CH4).
//Desde afuera solo se puede iniciar, cambiar el color, cambiar la velocidad y leer los valores.
//------------------------------------------------------------------------------------

#ifndef RGB_H //Pregunta si RGB_H todavía no se ha definido, para no incluir el archivo dos veces.
#define RGB_H //Lo define, así la próxima vez se salta todo el archivo.

#include <stdint.h>   //Permite usar uint32_t.

#define RGB_MS_MIN   500U     //respiración más rápida que acepta el comando vel (ms)
#define RGB_MS_MAX   5000U    //respiración más lenta

extern uint32_t rgb_r;        //color actual, 0 a 255 cada uno
extern uint32_t rgb_g;
extern uint32_t rgb_b;
extern uint32_t rgb_ms;       //duración de una respiración en ms

void rgb_init(void);                                     //TIM3 en PWM + DMA1 Stream2 en ráfaga, arranca en blanco
void rgb_color(uint32_t r, uint32_t g, uint32_t b);      //recalcula la tabla con ese color
uint32_t rgb_velocidad(uint32_t ms);                     //cambia TIMx_PSC y devuelve el PSC nuevo

#endif
