//Este archivo es la interfaz del acelerómetro MPU-6050 (pregunta 6), que está en el I2C2
//(dirección 0x68, AD0 a GND) y trabaja a 1 kHz y ±2 g. Cada vez que hay un dato nuevo el MPU
//sube su pin INT (PB1, EXTI1) y se leen los 6 bytes de la aceleración con HAL_I2C_Mem_Read_IT(),
//sin esperar en el programa principal. Desde afuera se leen la última muestra y la captura.
//------------------------------------------------------------------------------------

#ifndef MPU_H //Pregunta si MPU_H todavía no se ha definido, para no incluir el archivo dos veces.
#define MPU_H //Lo define, así la próxima vez se salta todo el archivo.

#include <stdint.h>         //Permite usar int16_t y uint32_t.
#include "stm32f4xx_hal.h"  //Trae el tipo HAL_StatusTypeDef.

#define MPU_N      512U     //muestras de una captura
#define MPU_FS     1000U    //frecuencia de muestreo en Hz
#define MPU_1G     16384    //cuentas que equivalen a 1 g en el rango de ±2 g
#define MPU_SIN_CAPTURA  (MPU_N + 1U)   //valor de mpu_n antes de la primera captura (no hay nada que imprimir)

extern int16_t mpu_x[MPU_N];          //la captura: aceleración en X, Y y Z
extern int16_t mpu_y[MPU_N];
extern int16_t mpu_z[MPU_N];
extern volatile uint32_t mpu_n;       //muestras guardadas de la captura; MPU_N = terminada; MPU_SIN_CAPTURA = nunca se ha hecho una
extern volatile int16_t mpu_ax;       //la última muestra, la usan la pelotita y el comando acel
extern volatile int16_t mpu_ay;
extern volatile int16_t mpu_az;
extern volatile uint32_t mpu_muestras;  //cuenta todas las muestras leídas (sirve para ver si siguen llegando)

HAL_StatusTypeDef mpu_init(void);     //arranca el I2C2, configura el MPU y el EXTI1. HAL_ERROR si el MPU no responde

#endif
