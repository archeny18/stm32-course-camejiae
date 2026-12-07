//Este módulo es el dueño del acelerómetro MPU-6050 (pregunta 6), que está en el I2C2. Cada
//vez que el MPU tiene un dato nuevo avisa con su pin INT, y la lectura la hacen las
//interrupciones, sin que el programa principal tenga que esperar:
//
//  MPU (dato listo) --> INT sube --> PB1 (EXTI1, flanco de subida) --> HAL_I2C_Mem_Read_IT(6 bytes)
//                   --> las interrupciones del I2C2 hacen la lectura --> HAL_I2C_MemRxCpltCallback()
//
//- El MPU muestrea a 1 kHz exactos: con DLPF_CFG = 1 su frecuencia base es 1 kHz (con 0 serían
//  8 kHz) y con SMPLRT_DIV = 0 no la divide: 1 kHz / (1 + 0) = 1 kHz.
//- El pin INT queda en alto hasta que se lee cualquier registro (INT_PIN_CFG). La misma lectura
//  de los datos lo baja, y el siguiente dato vuelve a subirlo: un flanco por muestra.
//- Cada dato son 2 bytes, primero el alto: ACCEL_XOUT_H, ACCEL_XOUT_L, ACCEL_YOUT_H... (0x3B a 0x40).
//- Con 1 kHz, 512 muestras duran 0.512 s y dan entre 5 ciclos (parlante a 10 Hz) y 51 ciclos
//  (a 100 Hz); a 100 Hz quedan 10 muestras por ciclo.
//------------------------------------------------------------------------------------

#include "stm32f4xx_hal.h"  //Funciones HAL para el GPIO, el EXTI y el I2C.
#include "mpu.h"            //Los prototipos de este módulo y el tamaño de la captura.
#include "i2c.h"            //Trae hi2c2 e i2c2_init(), el bus donde está el MPU.

#define MPU_ADDR          (0x68U << 1)   //AD0 a GND -> 0x68, corrida un bit para la HAL
#define MPU_ACCEL_XOUT_H  0x3BU          //primer registro de la aceleración
#define MPU_TIMEOUT       10U            //lo máximo que se espera cada escritura de la configuración, en ms

int16_t mpu_x[MPU_N];                 //la captura del eje X
int16_t mpu_y[MPU_N];                 //la captura del eje Y
int16_t mpu_z[MPU_N];                 //la captura del eje Z
volatile uint32_t mpu_n = MPU_SIN_CAPTURA;   //arranca sin captura: no hay una en curso ni una terminada
volatile int16_t mpu_ax = 0;          //la última muestra de cada eje, volatile porque la cambia una interrupción
volatile int16_t mpu_ay = 0;
volatile int16_t mpu_az = 0;
volatile uint32_t mpu_muestras = 0U;  //cuenta todas las muestras leídas, app.c la usa para ver si siguen llegando

static uint8_t mpu_bytes[6];          //aquí escribe la lectura por interrupciones (no puede ser local porque la HAL guarda el puntero)

//La configuración: pares {registro, valor} que se escriben en este orden
static uint8_t mpu_config[][2] = {
    {0x6BU, 0x01U},   //PWR_MGMT_1: SLEEP = 0 (lo despierta), CLKSEL = 001 (reloj del PLL del giroscopio X, más estable)
    {0x1AU, 0x01U},   //CONFIG: DLPF_CFG = 001 -> filtro del acelerómetro de 184 Hz y frecuencia base de 1 kHz
    {0x19U, 0x00U},   //SMPLRT_DIV = 0 -> muestreo = 1 kHz / (1 + 0) = 1 kHz
    {0x1CU, 0x00U},   //ACCEL_CONFIG: AFS_SEL = 00 -> ±2 g (16384 cuentas = 1 g)
    {0x37U, 0x30U},   //INT_PIN_CFG: LATCH_INT_EN = 1 (INT en alto hasta que se lea), INT_RD_CLEAR = 1 (se limpia con cualquier lectura)
    {0x38U, 0x01U},   //INT_ENABLE: DATA_RDY_EN = 1 (avisar cada dato listo)
};

//Arranca el I2C2, configura el MPU y prende la interrupción de su pin INT (PB1, EXTI1).
//Devuelve HAL_ERROR si el MPU no responde, y en ese caso el EXTI1 queda apagado.
//También sirve para volver a arrancar el MPU si dejan de llegar datos (lo llama app.c).
HAL_StatusTypeDef mpu_init(void)
{
    GPIO_InitTypeDef gpio = {0};      //estructura para configurar el pin INT, se inicia en cero

    HAL_NVIC_DisableIRQ(EXTI1_IRQn);  //que no arranque una lectura mientras se configura
    i2c2_init();

    //1. Configurar el MPU (escrituras normales, esperando a que terminen)
    for (uint32_t i = 0U; i < (sizeof mpu_config / sizeof mpu_config[0]); i++) {
        if (HAL_I2C_Mem_Write(&hi2c2, MPU_ADDR, mpu_config[i][0], I2C_MEMADD_SIZE_8BIT,
                              &mpu_config[i][1], 1U, MPU_TIMEOUT) != HAL_OK) {
            return HAL_ERROR;          //no responde: el EXTI1 queda apagado
        }
    }

    //2. PB1 (INT del MPU) como entrada con interrupción en el flanco de subida
    __HAL_RCC_GPIOB_CLK_ENABLE();     //RCC_AHB1ENR: GPIOBEN
    gpio.Pin  = GPIO_PIN_1;
    gpio.Mode = GPIO_MODE_IT_RISING;  //interrupción cuando el pin pasa de 0 a 1
    gpio.Pull = GPIO_PULLDOWN;        //el INT es push-pull; el pull-down solo evita flancos falsos si se suelta el cable
    HAL_GPIO_Init(GPIOB, &gpio);      //GPIOB_MODER: MODER1 = 00; GPIOB_PUPDR: 10; RCC_APB2ENR: SYSCFGEN; SYSCFG_EXTICR1: EXTI1 = 0001 (puerto B); EXTI_IMR: MR1 = 1; EXTI_RTSR: TR1 = 1

    //3. Una lectura para bajar el INT por si quedó en alto (si no, nunca habría flanco de subida).
    //   Si llega un dato mientras tanto, el flanco queda guardado en EXTI_PR y se atiende al habilitar el NVIC.
    if (HAL_I2C_Mem_Read(&hi2c2, MPU_ADDR, MPU_ACCEL_XOUT_H, I2C_MEMADD_SIZE_8BIT,
                         mpu_bytes, 6U, MPU_TIMEOUT) != HAL_OK) {
        return HAL_ERROR;
    }

    //4. Habilitar la interrupción del EXTI1 en el NVIC, desde aquí empiezan a llegar las muestras
    HAL_NVIC_SetPriority(EXTI1_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(EXTI1_IRQn);
    return HAL_OK;
}

//---- Interrupciones ----------------------------------------------------------------

//Interrupt handler de la línea EXTI1. El nombre tiene que ser igual al de la tabla de vectores.
void EXTI1_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_1);   //limpia EXTI_PR (PR1) y llama el callback
}

//La HAL llama este callback, dentro de la interrupción, cuando el MPU avisa que hay un dato
//nuevo. Arranca la lectura de los 6 bytes y retorna de una vez: la función solo genera el
//START (I2C_CR1: START = 1) y prende las interrupciones del I2C2 (I2C_CR2: ITEVTEN, ITBUFEN, ITERREN).
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == GPIO_PIN_1) {
        (void)HAL_I2C_Mem_Read_IT(&hi2c2, MPU_ADDR, MPU_ACCEL_XOUT_H, I2C_MEMADD_SIZE_8BIT, mpu_bytes, 6U);
    }
}

//La HAL llama este callback cuando terminó la lectura. Arma los tres números (byte alto
//primero), los guarda como la última muestra y, si hay una captura en curso, los agrega a ella.
void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C2) {
        mpu_ax = (int16_t)((mpu_bytes[0] << 8) | mpu_bytes[1]);   //ACCEL_XOUT_H, ACCEL_XOUT_L
        mpu_ay = (int16_t)((mpu_bytes[2] << 8) | mpu_bytes[3]);   //ACCEL_YOUT_H, ACCEL_YOUT_L
        mpu_az = (int16_t)((mpu_bytes[4] << 8) | mpu_bytes[5]);   //ACCEL_ZOUT_H, ACCEL_ZOUT_L
        mpu_muestras++;
        if (mpu_n < MPU_N) {          //hay una captura en curso
            mpu_x[mpu_n] = mpu_ax;
            mpu_y[mpu_n] = mpu_ay;
            mpu_z[mpu_n] = mpu_az;
            mpu_n++;                  //al llegar a MPU_N la captura queda terminada
        }
    }
}
