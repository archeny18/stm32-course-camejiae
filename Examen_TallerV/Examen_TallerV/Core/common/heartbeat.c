/* Core/common/heartbeat.c */

//Aquí ya encontramos cómo se genera realmente el heartbeat (pregunta 1).
//Se configura el GPIOA para controlar el LED de estado (PA5) y se utiliza el TIM4 para
//generar interrupciones periódicas que cambian su estado cada 250 ms.
//Se usa el TIM4 porque el TIM3 es el del LED RGB.
//
//  TIM4 a 100 MHz -> PSC = 9999 -> cuenta a 10 kHz (0.1 ms por cuenta)
//                 -> ARR = 2499 -> 2500 cuentas = 250 ms entre interrupciones
//------------------------------------------------------------------------------------

#include "stm32f4xx_hal.h"  //Funciones HAL para configurar el GPIO y el timer.
#include "heartbeat.h"      //El prototipo de heartbeat_init().
#include "system.h"         //Permite utilizar Error_Handler() y TIMER_CLK_HZ.

#define HB_TICK_HZ   10000U       //frecuencia del contador: 10 kHz, cada tick equivale a 0.1 ms
#define HB_MS        250U         //tiempo entre cambios del LED

static TIM_HandleTypeDef htim4;   //estructura que contiene la configuración del TIM4.
//Al utilizar static, esta variable queda limitada únicamente a este archivo, así que otros
//archivos del proyecto no pueden acceder directamente a ella ni modificar su contenido.

//Configura PA5 como salida para el LED y el TIM4 para que interrumpa cada 250 ms.
//Sigue el mismo orden de siempre: relojes, pin, base de tiempo e interrupción.
void heartbeat_init(void)
{
    GPIO_InitTypeDef gpio = {0};    //crea una estructura para configurar el pin del LED, se inicia en cero

    // Relojes
    //el puerto A para el LED y el TIM4 para el timer
    __HAL_RCC_GPIOA_CLK_ENABLE();   //RCC_AHB1ENR: GPIOAEN
    __HAL_RCC_TIM4_CLK_ENABLE();    //RCC_APB1ENR: TIM4EN

    // Pin del LED
    //PA5 como salida push-pull, el LED de estado
    gpio.Pin   = GPIO_PIN_5;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &gpio);    //GPIOA_MODER: MODER5 = 01 (salida); GPIOA_OTYPER, GPIOA_OSPEEDR

    // Base de tiempo
    //contar a 10 kHz hasta 2499, así cada interrupción llega a los 250 ms
    htim4.Instance               = TIM4;
    htim4.Init.Prescaler         = (TIMER_CLK_HZ / HB_TICK_HZ) - 1U;    //100 MHz / 10 kHz - 1 = 9999, cada incremento es 0.1 ms
    htim4.Init.CounterMode       = TIM_COUNTERMODE_UP;                  //configura el contador para que aumente desde cero
    htim4.Init.Period            = (HB_MS * (HB_TICK_HZ / 1000U)) - 1U;  //250 ms x 10 cuentas/ms - 1 = 2499 ticks antes de interrumpir
    htim4.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;              //mantiene la división del reloj del temporizador en 1
    htim4.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;       //habilita la precarga del registro ARR
    if (HAL_TIM_Base_Init(&htim4) != HAL_OK) {   //TIMx_PSC, TIMx_ARR; TIMx_CR1: DIR = 0, ARPE = 1
        Error_Handler();                         //si ocurre un error, detiene el programa
    }

    // Interrupción
    //primero el NVIC y después el timer con su interrupción de actualización
    HAL_NVIC_SetPriority(TIM4_IRQn, 3, 0);           //establece la prioridad de la interrupción del TIM4
    HAL_NVIC_EnableIRQ(TIM4_IRQn);                   //habilita la interrupción del TIM4 en el NVIC
    if (HAL_TIM_Base_Start_IT(&htim4) != HAL_OK) {   //TIMx_DIER: UIE = 1; TIMx_CR1: CEN = 1
        Error_Handler();
    }
}

//---- Interrupciones ----------------------------------------------------------------

//Interrupt handler del TIM4
void TIM4_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim4);   //entrega la interrupción a la HAL, que revisa TIMx_SR (UIF), lo limpia y llama el callback
}

//La HAL llama este callback en cada evento de actualización (cuando CNT llega a ARR)
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM4) {                //comprueba que la interrupción recibida corresponda al TIM4
        HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);   //GPIOA_BSRR: cambia el estado del LED, si está encendido lo apaga y viceversa
    }
}
