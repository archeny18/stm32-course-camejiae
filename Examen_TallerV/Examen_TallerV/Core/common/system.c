/* Core/common/system.c */

//Aquí encontramos las instrucciones que realmente ejecuta el microcontrolador para el reloj
//(pregunta 2): el procesador a 100 MHz y el MCO1 siempre activo en PA8.
//Camino del reloj: HSI (16 MHz) -> /M = 2 MHz -> xN = 200 MHz (VCO) -> /P = 100 MHz = SYSCLK.
//------------------------------------------------------------------------------------

#include "stm32f4xx_hal.h"  //Funciones HAL para configurar el RCC, el PWR y la flash.
#include "system.h"         //Los prototipos de este módulo.

//Pone el reloj del sistema en 100 MHz usando el HSI y el PLL, reparte ese reloj a los buses,
//enciende el cristal LSE y deja el MCO1 sacando el reloj por PA8.
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef osc = {0};   //configuración de los osciladores y del PLL
    RCC_ClkInitTypeDef clk = {0};   //configuración de los divisores de los buses

    // Regulador
    //para pasar de 84 MHz el regulador interno debe estar en la escala 1
    __HAL_RCC_PWR_CLK_ENABLE();                                     //RCC_APB1ENR: PWREN
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);  //PWR_CR: VOS = 11 (escala 1)

    // HSI + PLL
    //el HSI de 16 MHz entra al PLL, que lo sube a 100 MHz
    osc.OscillatorType      = RCC_OSCILLATORTYPE_HSI;
    osc.HSIState            = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState        = RCC_PLL_ON;
    osc.PLL.PLLSource       = RCC_PLLSOURCE_HSI;   //el PLL se alimenta del HSI de 16 MHz
    osc.PLL.PLLM            = 8U;                  //16 MHz / 8 = 2 MHz (entrada del VCO)
    osc.PLL.PLLN            = 100U;                //2 MHz x 100 = 200 MHz (VCO)
    osc.PLL.PLLP            = RCC_PLLP_DIV2;       //200 MHz / 2 = 100 MHz (SYSCLK)
    osc.PLL.PLLQ            = 4U;                  //salida para USB, no se usa (debe valer entre 2 y 15)
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) {       //RCC_CR: HSION, PLLON; RCC_PLLCFGR: PLLSRC, PLLM, PLLN, PLLP, PLLQ
        Error_Handler();                           //si ocurre un error, detiene el programa
    }

    // Buses
    //AHB = 100 MHz, APB1 = 50 MHz (su máximo), APB2 = 100 MHz
    clk.ClockType      = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;  //el reloj del sistema sale del PLL
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;          //100 MHz
    clk.APB1CLKDivider = RCC_HCLK_DIV2;            //100 / 2 = 50 MHz
    clk.APB2CLKDivider = RCC_HCLK_DIV1;            //100 MHz
    //a 100 MHz y 3.3 V la flash necesita 3 wait states (de 90 a 100 MHz)
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_3) != HAL_OK) {  //FLASH_ACR: LATENCY = 3; RCC_CFGR: SW, HPRE, PPRE1, PPRE2
        Error_Handler();
    }

    // LSE
    //el cristal de 32.768 kHz de la Nucleo. Va aparte y sin Error_Handler para que,
    //si el cristal no arranca, el resto del programa siga funcionando.
    osc.OscillatorType = RCC_OSCILLATORTYPE_LSE;
    osc.LSEState       = RCC_LSE_ON;
    osc.PLL.PLLState   = RCC_PLL_NONE;             //no tocar el PLL que ya está andando
    (void)HAL_RCC_OscConfig(&osc);                 //PWR_CR: DBP (acceso al dominio de backup); RCC_BDCR: LSEON

    // MCO1
    //en PA8, arranca mostrando el PLL / 5 = 20 MHz. Se cambia con los comandos mco y mcopre.
    HAL_RCC_MCOConfig(RCC_MCO1, RCC_MCO1SOURCE_PLLCLK, RCC_MCODIV_5);  //RCC_CFGR: MCO1, MCO1PRE; PA8 en AF0
}

//Detiene todo cuando pasa un error crítico, así el programa no sigue trabajando en un estado incorrecto.
void Error_Handler(void)
{
    __disable_irq();     //Deshabilita las interrupciones globales del microcontrolador. Por ejemplo, el heartbeat deja de
                         //parpadear porque depende de una interrupción, y eso sirve como diagnóstico visual.
    while (1) {
        //Crea un ciclo infinito para mantener al microcontrolador detenido en este punto.
        //Esto también es útil durante la depuración, porque podemos colocar un breakpoint
        //y observar desde el debugger en qué momento ocurrió el error.
    }
}
