/* Core/common/system.h */
// Se declaran dos funciones; una para configurar el reloj (pregunta 2) y otra para
//gestionar posibles errores durante la ejecución del programa.
//------------------------------------------------------------------------------------

#ifndef SYSTEM_H //Pregunta si SYSTEM_H todavía no se ha definido, para no incluir el archivo dos veces.
#define SYSTEM_H //Lo define, así la próxima vez se salta todo el archivo.

//Reloj que les llega a TIM2, TIM3 y TIM4 (bus APB1). PCLK1 queda en 50 MHz y, como el
//prescaler del APB1 no es 1, el hardware se lo duplica a los timers: 2 x 50 = 100 MHz.
#define TIMER_CLK_HZ  100000000U

void SystemClock_Config(void); //SYSCLK a 100 MHz desde HSI + PLL, enciende el LSE y deja el MCO1 activo en PA8.

void Error_Handler(void);      //Deshabilita las interrupciones y mantiene al microcontrolador en un bucle infinito,
                               //permite detener la ejecución cuando ocurre un error crítico.

#endif
