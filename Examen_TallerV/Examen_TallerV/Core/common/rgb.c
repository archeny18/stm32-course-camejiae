//Este módulo es el dueño del TIM3 y hace "respirar" el LED RGB (pregunta 7), como en el
//tutorial DMA Breathing LED pero con 3 canales. El brillo de cada color sale de una tabla
//con forma de seno, y es el DMA el que la va pasando al timer, sin usar la CPU:
//
//  TIM3 update --> pedido de DMA (TIM3_UP = DMA1 Stream2 Channel 5) --> 4 palabras de rgb_tabla
//              --> TIMx_DMAR --> TIMx_CCR1, CCR2, CCR3, CCR4 (modo ráfaga del timer)
//
//- Modo ráfaga: TIMx_DCR dice desde qué registro se escribe (DBA = CCR1) y cuántos (DBL = 4).
//  Cada escritura del DMA en TIMx_DMAR cae en el siguiente: CCR1, CCR2, CCR3, CCR4. Así con un
//  solo stream se cambian los 3 colores en cada update. CCR2 va siempre en 0 (el CH2 no se usa).
//- El DMA está en modo circular: al terminar la tabla vuelve a empezar solo, sin la CPU.
//- Ánodo común: el LED prende cuando el pin está en BAJO. Con la polaridad invertida
//  (CCxP = 1) la salida está en bajo mientras CNT < CCRx, así que un CCR alto = más brillo.
//- Lecciones del tutorial: los handles son globales (la HAL guarda punteros a ellos), existe el
//  DMA1_Stream2_IRQHandler, no se usa HAL_TIM_PWM_Start_DMA() (arma el DMA del CC1, no el del
//  update), la tabla se escala al Period y su tamaño va de acuerdo con la frecuencia de update.
//
//  Period = 999 (1000 cuentas, el seno de la tabla llega a 999)
//  update = 100 MHz / (PSC + 1) / 1000. Con PSC = 149: 666.7 Hz (también es la frecuencia del PWM)
//  respiración = 1000 entradas / 666.7 Hz = 1.5 s

//El heartbeat usa el TIM4, así que los dos timers no se estorban.
//------------------------------------------------------------------------------------

#include <math.h>           //Permite utilizar sinf() para armar la tabla.
#include "stm32f4xx_hal.h"  //Funciones HAL para configurar el GPIO, el timer y el DMA.
#include "rgb.h"            //Los prototipos de este módulo.
#include "system.h"         //Permite utilizar Error_Handler() y TIMER_CLK_HZ.

#define RGB_N        1000U  //entradas de la tabla, una por cada update
#define RGB_PERIODO  1000U  //cuentas del PWM: Period = 999

uint32_t rgb_r  = 255U;     //color actual, arranca en blanco
uint32_t rgb_g  = 255U;
uint32_t rgb_b  = 255U;
uint32_t rgb_ms = 1500U;    //duración de una respiración, en ms

TIM_HandleTypeDef htim3;                     //el handle del TIM3; global porque la HAL se queda con punteros a los dos handles
DMA_HandleTypeDef hdma_tim3_up;              //el handle del DMA1 Stream2, global por la misma razón

static uint32_t rgb_tabla[RGB_N][4];         //CCR1..CCR4 de cada update. uint32_t porque el DMA mueve palabras (WORD)

//Configura el TIM3 en PWM con los canales 1, 3 y 4, arma la tabla y arranca el DMA en ráfaga.
//Sigue el mismo orden de siempre: relojes, pines, base de tiempo, canales, DMA, NVIC y arranque.
void rgb_init(void)
{
    GPIO_InitTypeDef gpio = {0};       //configuración de los pines
    TIM_OC_InitTypeDef canal = {0};    //configuración de los canales de salida

    // Relojes
    //los puertos A y C para los pines, el TIM3 y el DMA1 (antes de HAL_DMA_Init)
    __HAL_RCC_GPIOA_CLK_ENABLE();   //RCC_AHB1ENR: GPIOAEN
    __HAL_RCC_GPIOC_CLK_ENABLE();   //RCC_AHB1ENR: GPIOCEN
    __HAL_RCC_TIM3_CLK_ENABLE();    //RCC_APB1ENR: TIM3EN
    __HAL_RCC_DMA1_CLK_ENABLE();    //RCC_AHB1ENR: DMA1EN

    // Pines
    //PA6 = TIM3_CH1 (R), PC8 = TIM3_CH3 (G), PC9 = TIM3_CH4 (B), todos con la función alterna AF2
    gpio.Pin       = GPIO_PIN_6;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF2_TIM3;
    HAL_GPIO_Init(GPIOA, &gpio);    //GPIOA_MODER: MODER6 = 10 (alterna); GPIOA_AFRL: AFRL6 = 2
    gpio.Pin       = GPIO_PIN_8 | GPIO_PIN_9;    //lo demás queda igual, solo cambian los pines
    HAL_GPIO_Init(GPIOC, &gpio);    //GPIOC_MODER: MODER8 = MODER9 = 10; GPIOC_AFRH: AFRH8 = AFRH9 = 2

    // Base de tiempo
    //contar de 0 a 999 con el prescaler que da una respiración de rgb_ms
    htim3.Instance               = TIM3;
    htim3.Init.Prescaler         = ((rgb_ms * (TIMER_CLK_HZ / 1000U)) / (RGB_N * RGB_PERIODO)) - 1U;   //igual que en rgb_velocidad(): 1500 ms -> 149
    htim3.Init.CounterMode       = TIM_COUNTERMODE_UP;    //cuenta hacia arriba desde cero
    htim3.Init.Period            = RGB_PERIODO - 1U;      //999
    htim3.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_PWM_Init(&htim3) != HAL_OK) {   //TIMx_PSC = 149, TIMx_ARR = 999; TIMx_CR1: ARPE = 1
        Error_Handler();
    }

    // Canales
    //1, 3 y 4 en PWM1 con polaridad invertida (ánodo común). Arrancan en 0 y el DMA los cambia
    canal.OCMode     = TIM_OCMODE_PWM1;
    canal.Pulse      = 0U;
    canal.OCPolarity = TIM_OCPOLARITY_LOW;      //salida en bajo mientras CNT < CCRx, que es cuando el LED prende
    canal.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_PWM_ConfigChannel(&htim3, &canal, TIM_CHANNEL_1) != HAL_OK) {  //TIMx_CCMR1: OC1M = 110, OC1PE = 1; TIMx_CCER: CC1P = 1
        Error_Handler();
    }
    if (HAL_TIM_PWM_ConfigChannel(&htim3, &canal, TIM_CHANNEL_3) != HAL_OK) {  //TIMx_CCMR2: OC3M = 110, OC3PE = 1; TIMx_CCER: CC3P = 1
        Error_Handler();
    }
    if (HAL_TIM_PWM_ConfigChannel(&htim3, &canal, TIM_CHANNEL_4) != HAL_OK) {  //TIMx_CCMR2: OC4M = 110, OC4PE = 1; TIMx_CCER: CC4P = 1
        Error_Handler();
    }

    // Tabla
    //con forma de seno, arranca en blanco
    rgb_color(rgb_r, rgb_g, rgb_b);

    // DMA
    //de la tabla (memoria) a TIMx_DMAR (periférico), en modo circular
    hdma_tim3_up.Instance                 = DMA1_Stream2;
    hdma_tim3_up.Init.Channel             = DMA_CHANNEL_5;           //DMA1 Stream2 Channel 5 = TIM3_UP
    hdma_tim3_up.Init.Direction           = DMA_MEMORY_TO_PERIPH;
    hdma_tim3_up.Init.PeriphInc           = DMA_PINC_DISABLE;        //siempre el mismo registro, TIMx_DMAR
    hdma_tim3_up.Init.MemInc              = DMA_MINC_ENABLE;         //en la tabla avanza una palabra cada vez
    hdma_tim3_up.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;     //32 bits a los dos lados (tabla uint32_t)
    hdma_tim3_up.Init.MemDataAlignment    = DMA_MDATAALIGN_WORD;
    hdma_tim3_up.Init.Mode                = DMA_CIRCULAR;            //al terminar la tabla vuelve a empezar
    hdma_tim3_up.Init.Priority            = DMA_PRIORITY_MEDIUM;
    hdma_tim3_up.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_tim3_up) != HAL_OK) {   //DMA_SxCR: CHSEL = 101, DIR = 01, MINC = 1, PSIZE = MSIZE = 10, CIRC = 1, PL = 01
        Error_Handler();
    }
    __HAL_LINKDMA(&htim3, hdma[TIM_DMA_ID_UPDATE], hdma_tim3_up);   //htim3.hdma[UPDATE] = &hdma_tim3_up y Parent = &htim3

    // NVIC
    //la interrupción del DMA1 Stream2 (mitad y fin de la tabla), aunque no se use para nada
    HAL_NVIC_SetPriority(DMA1_Stream2_IRQn, 3, 0);
    HAL_NVIC_EnableIRQ(DMA1_Stream2_IRQn);

    // Arranque
    //primero el DMA en ráfaga (arma el pedido del update) y después el PWM (prende salidas y contador)
    if (HAL_TIM_DMABurst_MultiWriteStart(&htim3, TIM_DMABASE_CCR1, TIM_DMA_UPDATE, (uint32_t *)rgb_tabla,
                                         TIM_DMABURSTLENGTH_4TRANSFERS, RGB_N * 4U) != HAL_OK) {
        //DMA_SxPAR = &TIMx_DMAR, DMA_SxM0AR = rgb_tabla, DMA_SxNDTR = 4000; TIMx_DCR: DBA = 01101 (CCR1), DBL = 00011 (4); TIMx_DIER: UDE = 1
        Error_Handler();
    }
    if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1) != HAL_OK) {   //TIMx_CCER: CC1E = 1; TIMx_CR1: CEN = 1
        Error_Handler();
    }
    if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3) != HAL_OK) {   //TIMx_CCER: CC3E = 1
        Error_Handler();
    }
    if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_4) != HAL_OK) {   //TIMx_CCER: CC4E = 1
        Error_Handler();
    }
}

//Recalcula la tabla: medio seno (0 a pi = una respiración completa) escalado al Period y
//multiplicado por cada color / 255. El DMA sigue leyendo mientras tanto; a lo más una
//respiración sale mezclada entre el color viejo y el nuevo.
void rgb_color(uint32_t r, uint32_t g, uint32_t b)
{
    for (uint32_t i = 0U; i < RGB_N; i++) {
        float s = sinf((3.14159265f * (float)i) / (float)RGB_N) * (float)(RGB_PERIODO - 1U);   //0 a 999

        rgb_tabla[i][0] = (uint32_t)((s * (float)r) / 255.0f);   //CCR1: rojo
        rgb_tabla[i][1] = 0U;                                    //CCR2: el CH2 no se usa
        rgb_tabla[i][2] = (uint32_t)((s * (float)g) / 255.0f);   //CCR3: verde
        rgb_tabla[i][3] = (uint32_t)((s * (float)b) / 255.0f);   //CCR4: azul
    }
    rgb_r = r;      //se guarda el color para la pantalla 2 del OLED
    rgb_g = g;
    rgb_b = b;
}

//Cambia la velocidad con el prescaler y devuelve el PSC nuevo. Una respiración dura RGB_N updates:
//  ms = RGB_N x RGB_PERIODO x (PSC + 1) / 100 MHz x 1000  ->  PSC + 1 = ms x 100000 / 1000000 = ms / 10
//Cada unidad del PSC son 10 ms, así que se redondea a la decena más cercana (1234 -> 1230 ms,
//PSC = 122) y rgb_ms guarda la duración real, la que muestran el OLED y el comando vel.
//El PSC nuevo entra en el siguiente update (TIMx_PSC siempre tiene precarga), sin saltos.
uint32_t rgb_velocidad(uint32_t ms)
{
    const uint32_t ms_por_paso = (RGB_N * RGB_PERIODO) / (TIMER_CLK_HZ / 1000U);   //10 ms por cada unidad del PSC
    uint32_t psc = ((ms + (ms_por_paso / 2U)) / ms_por_paso) - 1U;                 //por ejemplo 1500 ms -> 149

    __HAL_TIM_SET_PRESCALER(&htim3, psc);   //TIMx_PSC
    rgb_ms = (psc + 1U) * ms_por_paso;      //la duración que de verdad quedó
    return psc;
}

//---- Interrupciones ----------------------------------------------------------------

//Interrupt handler del DMA1 stream 2. Sin él, el primer aviso del DMA (mitad o fin de la tabla)
//saltaría al handler por defecto, que es un bucle infinito, y se congelaría todo.
void DMA1_Stream2_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_tim3_up);   //revisa DMA_LISR (HTIF2, TCIF2), limpia con DMA_LIFCR y llama los callbacks
}
