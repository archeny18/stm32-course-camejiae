//Este módulo es el dueño de los dos buses I2C. Configura los pines y el periférico de cada
//bus, y tiene una función que destraba el bus cuando un esclavo se quedó sujetando SDA.
//  - I2C1 a 100 kHz (modo estándar, el máximo que soporta el DS1307): RTC y OLED.
//  - I2C2 a 400 kHz (modo rápido, lo soporta el MPU-6050): solo el MPU.

//Las resistencias de pull-up de 4.7k están en la protoboard, las internas solo ayudan.
//------------------------------------------------------------------------------------

#include "stm32f4xx_hal.h"  //Funciones HAL para configurar el GPIO y el I2C.
#include "i2c.h"            //Los prototipos de este módulo.
#include "system.h"         //Permite utilizar Error_Handler().

I2C_HandleTypeDef hi2c1;   //el handle del I2C1, global porque lo usan ds1307.c y oled.c
I2C_HandleTypeDef hi2c2;   //el handle del I2C2, global porque lo usa mpu.c

static void i2c_liberar_bus(uint16_t scl, uint16_t sda);  //prototipo de la función que destraba un bus

//Configura el I2C1 a 100 kHz en PB8 (SCL) y PB7 (SDA), sin interrupciones (polling).
//Sigue el mismo orden de siempre, relojes, pines y periférico, pero antes de entregarle
//los pines al I2C se destraba el bus por si quedó a mitad de una transferencia.
void i2c1_init(void)
{
    GPIO_InitTypeDef gpio = {0};    //estructura para configurar los pines, se inicia en cero

    // Relojes
    //el puerto B para los pines y el I2C1
    __HAL_RCC_GPIOB_CLK_ENABLE();   //RCC_AHB1ENR: GPIOBEN
    __HAL_RCC_I2C1_CLK_ENABLE();    //RCC_APB1ENR: I2C1EN

    // Bus
    //por si el micro se reinició en medio de una transferencia
    i2c_liberar_bus(GPIO_PIN_8, GPIO_PIN_7);

    // Pines
    //PB8 = SCL y PB7 = SDA (como en el montaje), los dos con la función alterna AF4
    gpio.Pin       = GPIO_PIN_8 | GPIO_PIN_7;
    gpio.Mode      = GPIO_MODE_AF_OD;              //open drain, el I2C solo baja la línea y la resistencia la sube
    gpio.Pull      = GPIO_PULLUP;                  //el pull-up interno ayuda a los de 4.7k de la protoboard
    gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &gpio);    //GPIOB_MODER: 10; GPIOB_OTYPER: 1 (open drain); GPIOB_AFRL: AFRL7 = 4; GPIOB_AFRH: AFRH8 = 4

    // Periférico
    //maestro a 100 kHz con direcciones de 7 bits
    hi2c1.Instance             = I2C1;
    hi2c1.Init.ClockSpeed      = 100000U;                    //100 kHz, modo estándar
    hi2c1.Init.DutyCycle       = I2C_DUTYCYCLE_2;            //solo cuenta en modo rápido
    hi2c1.Init.OwnAddress1     = 0U;                         //como maestro no necesita dirección propia
    hi2c1.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT;    //direcciones de 7 bits
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;      //deja que el esclavo estire el reloj si lo necesita
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) {   //I2C_CR2: FREQ = 50 (MHz del APB1); I2C_CCR; I2C_TRISE; I2C_CR1: PE = 1
        Error_Handler();                    //si falla, el LED de estado se congela
    }
}

//Configura el I2C2 a 400 kHz en PB10 (SCL) y PB9 (SDA), con sus interrupciones, porque
//el MPU se lee con HAL_I2C_Mem_Read_IT(). Mismo orden: relojes, bus, pines, periférico y NVIC.
void i2c2_init(void)
{
    GPIO_InitTypeDef gpio = {0};    //estructura para configurar los pines, se inicia en cero

    // Relojes
    //el puerto B para los pines y el I2C2
    __HAL_RCC_GPIOB_CLK_ENABLE();   //RCC_AHB1ENR: GPIOBEN
    __HAL_RCC_I2C2_CLK_ENABLE();    //RCC_APB1ENR: I2C2EN

    // Bus
    //el MPU se lee 1000 veces por segundo, así que es fácil que un reset lo pille a mitad de un byte
    i2c_liberar_bus(GPIO_PIN_10, GPIO_PIN_9);

    // Pines
    //PB10 = SCL con AF4 y PB9 = SDA con AF9 (en PB9 el I2C2 está en la AF9, no en la AF4)
    gpio.Pin       = GPIO_PIN_10;
    gpio.Mode      = GPIO_MODE_AF_OD;              //open drain, igual que en el I2C1
    gpio.Pull      = GPIO_PULLUP;
    gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF4_I2C2;
    HAL_GPIO_Init(GPIOB, &gpio);    //GPIOB_MODER: MODER10 = 10; GPIOB_OTYPER: OT10 = 1; GPIOB_AFRH: AFRH10 = 4
    gpio.Pin       = GPIO_PIN_9;                   //lo demás queda igual, solo cambian el pin y la AF
    gpio.Alternate = GPIO_AF9_I2C2;
    HAL_GPIO_Init(GPIOB, &gpio);    //GPIOB_MODER: MODER9 = 10; GPIOB_OTYPER: OT9 = 1; GPIOB_AFRH: AFRH9 = 9

    // Periférico
    //maestro a 400 kHz (modo rápido) con direcciones de 7 bits
    hi2c2.Instance             = I2C2;
    hi2c2.Init.ClockSpeed      = 400000U;                    //400 kHz, modo rápido
    hi2c2.Init.DutyCycle       = I2C_DUTYCYCLE_2;            //en modo rápido: tiempo en bajo = 2 x tiempo en alto
    hi2c2.Init.OwnAddress1     = 0U;                         //como maestro no necesita dirección propia
    hi2c2.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT;    //direcciones de 7 bits
    hi2c2.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c2.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c2.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;      //deja que el esclavo estire el reloj si lo necesita
    if (HAL_I2C_Init(&hi2c2) != HAL_OK) {   //I2C_CR2: FREQ = 50; I2C_CCR: F/S = 1 (rápido), DUTY = 0, CCR; I2C_TRISE; I2C_CR1: PE = 1
        Error_Handler();                    //si falla, el LED de estado se congela
    }

    // NVIC
    //las interrupciones de eventos (EV) y de errores (ER) del I2C2, las usa HAL_I2C_Mem_Read_IT() en mpu.c
    HAL_NVIC_SetPriority(I2C2_EV_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(I2C2_EV_IRQn);
    HAL_NVIC_SetPriority(I2C2_ER_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(I2C2_ER_IRQn);
}

//---- Interrupciones ----------------------------------------------------------------

//Interrupt handler de los eventos del I2C2. El nombre tiene que ser igual al de la tabla de
//vectores, si no nunca se llama. Lo único que hace es pasarle el evento a la HAL.
void I2C2_EV_IRQHandler(void)
{
    HAL_I2C_EV_IRQHandler(&hi2c2);   //la HAL revisa I2C_SR1/I2C_SR2 (SB, ADDR, TXE, RXNE, BTF) y avanza la transferencia
}

//Interrupt handler de los errores del I2C2.
void I2C2_ER_IRQHandler(void)
{
    HAL_I2C_ER_IRQHandler(&hi2c2);   //errores: I2C_SR1 (BERR, ARLO, AF = NACK, OVR)
}

//---- Funciones privadas ------------------------------------------------------------

//Si el micro se reinicia (por ejemplo al empezar un debug) en medio de una transferencia, un
//esclavo puede quedar sujetando SDA en bajo, esperando los pulsos de reloj que faltaban de su
//byte. Así el I2C ve el bus ocupado (I2C_SR2: BUSY) y todas las transferencias fallan.
//Con 9 pulsos en SCL el esclavo termina su byte y suelta SDA, y con un STOP queda libre el bus.
//Los dos buses están en el puerto B, así que solo cambian los pines.
static void i2c_liberar_bus(uint16_t scl, uint16_t sda)
{
    GPIO_InitTypeDef gpio = {0};    //estructura para configurar los pines, se inicia en cero

    //1. Los dos pines como salidas open drain, empezando liberados (en 1)
    HAL_GPIO_WritePin(GPIOB, scl | sda, GPIO_PIN_SET);   //GPIOB_BSRR: las dos líneas en 1 (liberadas)
    gpio.Pin   = scl | sda;
    gpio.Mode  = GPIO_MODE_OUTPUT_OD;
    gpio.Pull  = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB, &gpio);    //GPIOB_MODER: 01 (salida); GPIOB_OTYPER: 1 (open drain)

    //2. 9 pulsos en SCL para que el esclavo termine el byte que tenía a medias
    for (uint32_t i = 0U; i < 9U; i++) {
        HAL_GPIO_WritePin(GPIOB, scl, GPIO_PIN_RESET);
        HAL_Delay(1U);
        HAL_GPIO_WritePin(GPIOB, scl, GPIO_PIN_SET);
        HAL_Delay(1U);
    }

    //3. Un START y un STOP para que todos los esclavos queden esperando una transferencia nueva
    HAL_GPIO_WritePin(GPIOB, sda, GPIO_PIN_RESET);      //con SCL en alto: SDA baja (START)...
    HAL_Delay(1U);
    HAL_GPIO_WritePin(GPIOB, sda, GPIO_PIN_SET);        //...y sube (STOP)
    HAL_Delay(1U);
}
