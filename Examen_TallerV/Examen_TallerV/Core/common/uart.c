//**********----*****---------***********----------------*******************---********
//La USART2 de la Tarea 3 (etapa 4, ping-pong). La recepción usa dos bloques que se turnan:
//mientras el DMA llena uno, uart_loop() trabaja con el otro, así nunca se pisan los datos.
//Si los dos están ocupados, la recepción se pausa hasta que uart_loop() libere uno.
//La transmisión también va por DMA, así que enviar un mensaje no deja quieto al programa.

//Único cambio importante frente a la Tarea 3: si el texto no cabe en tx_fill, uart_print()
//lo copia por pedazos, esperando a que el DMA termine para mandar lo que hay. Así el comando
//datos puede imprimir las 512 muestras X Y Z (unos 10 KB) y help su lista (~750 bytes) con
//buffers de solo 256 bytes.
//------------------------------------------------------------------------------------

#include <stdbool.h>        //Permite usar el tipo bool (true/false).
#include <string.h>         //Permite utilizar strlen() y memcpy().
#include "stm32f4xx_hal.h"  //Funciones HAL para configurar y utilizar los periféricos.
#include "uart.h"           //Los prototipos de este módulo.
#include "system.h"         //Permite utilizar Error_Handler().
#include "cmd_parser.h"     //El parser que separa una línea en comando y argumentos.
#include "commands.h"       //Lo que hace cada comando.

#define RX_BLOCK_SIZE  64U       //tamaño de cada bloque de recepción. Los dos juntos (128 bytes) guardan una línea
                                 //pegada de golpe mientras el bucle está ocupado con el OLED (~95 ms de cada 100 ms)
#define TX_BUF_SIZE    256U      //tamaño de los buffers de transmisión
#define LINE_MAX_LEN   63U       //la línea más larga que aceptamos, sin contar el '\0'

//Eco: devolver cada tecla al terminal para que se vea lo que se escribe.
//El Serial Monitor de VS Code (eclipse-cdt) ya muestra él mismo cada tecla (eco local), y si
//el micro también la devuelve se ve doble ("hheellpp"). Por eso va en 0.
//Con un terminal sin eco local (picocom, PuTTY, minicom) poner 1 para ver lo que se escribe.
#define UART_ECHO      0U

//Una estructura que agrupa todo lo de un bloque, sus bytes, cuántos llegaron y de quién es
typedef struct {
    uint8_t data[RX_BLOCK_SIZE];            //aquí el DMA escribe los bytes
    volatile uint16_t size;                 //cuántos bytes llegaron, vale cuando ready es true
    volatile bool ready;                    //en true el bloque es de uart_loop(), en false es del DMA
} rx_block_t;

static rx_block_t rx_block[2];                     //los dos bloques, A (0) y B (1)
static volatile uint8_t rx_dma_index = 0U;         //el bloque que el DMA está llenando ahora
static volatile bool rx_paused = false;            //queda en true si los dos bloques estaban ocupados y se paró la recepción

static UART_HandleTypeDef huart2;              //el handle con la configuración de la USART2
static DMA_HandleTypeDef hdma_usart2_rx;       //el handle del DMA de recepción, static porque la HAL se queda con un puntero a él
static DMA_HandleTypeDef hdma_usart2_tx;       //el handle del DMA de transmisión, static por la misma razón

static uint8_t tx_fill[TX_BUF_SIZE];           //aquí se va dejando el texto por enviar
static uint16_t tx_fill_len = 0U;              //cuántos bytes hay esperando en tx_fill
static uint8_t tx_dma_buf[TX_BUF_SIZE];        //de aquí lee el DMA mientras envía, y nadie más lo toca
static volatile bool tx_busy = false;          //queda en true mientras el DMA está enviando

static char line[LINE_MAX_LEN + 1U];  //la línea que se está escribiendo, con un espacio extra para el '\0'
static uint16_t line_len = 0U;        //cuántos caracteres lleva la línea
static bool line_too_long = false;    //se pone en true si la línea se pasó del máximo

//prototipos de las funciones privadas
static void uart2_start_rx(void);
static void uart2_send_bytes(const uint8_t *data, uint16_t length);
static void uart2_flush(void);
static void line_add_byte(uint8_t new_byte);
static void line_execute(void);

//Llena el handle de la USART2 y llama a HAL_UART_Init(). Los relojes, pines, DMA y NVIC
//los configura HAL_UART_MspInit(), que HAL_UART_Init() llama por sí sola.
void uart_init(void)
{
    // Periférico
    //115200 baudios, 8 bits, sin paridad, 1 bit de parada, TX y RX, sin control de flujo
    huart2.Instance          = USART2;
    huart2.Init.BaudRate     = 115200U;                //USART_BRR: mantisa y fracción para 115200 con PCLK1 = 50 MHz
    huart2.Init.WordLength   = UART_WORDLENGTH_8B;     //USART_CR1: M = 0
    huart2.Init.StopBits     = UART_STOPBITS_1;        //USART_CR2: STOP = 00
    huart2.Init.Parity       = UART_PARITY_NONE;       //USART_CR1: PCE = 0
    huart2.Init.Mode         = UART_MODE_TX_RX;        //USART_CR1: TE = 1, RE = 1
    huart2.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;   //USART_CR1: OVER8 = 0
    if (HAL_UART_Init(&huart2) != HAL_OK) {            //al final USART_CR1: UE = 1
        Error_Handler();                               //si falla, el LED de estado se congela
    }

    // Arranque
    //la primera recepción por DMA, en el bloque A
    uart2_start_rx();
}

//El bucle de la UART. Si el DMA ya terminó el siguiente bloque, pasa cada byte a la línea,
//devuelve el bloque y, si la recepción estaba pausada, la vuelve a arrancar.
//Al final manda a enviar el texto que esté esperando.
void uart_loop(void)
{
    static uint8_t read_index = 0U;         //el bloque que toca leer ahora

    if (rx_block[read_index].ready) {
        bool restart_aux;

        for (uint16_t i = 0U; i < rx_block[read_index].size; i++) {
            line_add_byte(rx_block[read_index].data[i]);
        }

        __disable_irq();                          //devolver el bloque y leer rx_paused sin que el callback se meta en medio
        rx_block[read_index].ready = false;
        restart_aux = rx_paused;
        rx_paused = false;
        __enable_irq();

        if (restart_aux) {
            rx_dma_index = read_index;            //la recepción estaba esperando justo este bloque
            uart2_start_rx();
        }
        read_index = (uint8_t)(1U - read_index);  //los bloques se usan por turnos A, B, A...
    }

    uart2_flush();
}

//Agrega un texto (un string de C) a lo que espera para ser enviado.
void uart_print(const char *texto)
{
    uart2_send_bytes((const uint8_t *)texto, (uint16_t)strlen(texto));
}

//---- Interrupciones ----------------------------------------------------------------

//Interrupt handler de la USART2, por aquí llegan el IDLE, los errores y el fin de una transmisión.
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2);
}

//Interrupt handler del DMA1 stream 5, el de recepción (aviso de bloque lleno TC y errores).
void DMA1_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_rx);
}

//Interrupt handler del DMA1 stream 6, el de transmisión.
void DMA1_Stream6_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_tx);
}

//HAL_UART_Init() llama esta función justo antes de escribir los registros de la USART.
//Aquí se prepara todo lo que rodea a la USART2: relojes, pines, los dos streams de DMA y el NVIC.
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
    GPIO_InitTypeDef gpio = {0};

    if (huart->Instance != USART2) {
        return;    //solo nos interesa la USART2
    }

    // Relojes
    //la USART2, el puerto A para los pines y el DMA1
    __HAL_RCC_USART2_CLK_ENABLE();   //RCC_APB1ENR: USART2EN
    __HAL_RCC_GPIOA_CLK_ENABLE();    //RCC_AHB1ENR: GPIOAEN
    __HAL_RCC_DMA1_CLK_ENABLE();     //RCC_AHB1ENR: DMA1EN

    // Pines
    //PA2 = TX y PA3 = RX, con la función alterna AF7
    gpio.Pin       = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_PULLUP;            //la línea UART en reposo está en alto
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &gpio);     //GPIOA_MODER: 10 (alterna); GPIOA_AFRL: AFRL2 = AFRL3 = 7

    // DMA de recepción
    //el stream 5 con el canal 4 es el que está conectado a USART2_RX
    hdma_usart2_rx.Instance                 = DMA1_Stream5;
    hdma_usart2_rx.Init.Channel             = DMA_CHANNEL_4;
    hdma_usart2_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY;  //del USART_DR a la memoria
    hdma_usart2_rx.Init.PeriphInc           = DMA_PINC_DISABLE;      //siempre el mismo registro de datos
    hdma_usart2_rx.Init.MemInc              = DMA_MINC_ENABLE;       //en memoria avanza una posición cada vez
    hdma_usart2_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart2_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    hdma_usart2_rx.Init.Mode                = DMA_NORMAL;            //se detiene cuando el bloque se llena
    hdma_usart2_rx.Init.Priority            = DMA_PRIORITY_HIGH;
    hdma_usart2_rx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_usart2_rx) != HAL_OK) {   //DMA_SxCR: CHSEL = 4, DIR = 00, MINC, PL
        Error_Handler();
    }
    __HAL_LINKDMA(huart, hdmarx, hdma_usart2_rx);   //con esto la UART ya sabe cuál es su DMA de recepción

    // DMA de transmisión
    //el stream 6 con el canal 4 es el que está conectado a USART2_TX
    hdma_usart2_tx.Instance                 = DMA1_Stream6;
    hdma_usart2_tx.Init.Channel             = DMA_CHANNEL_4;
    hdma_usart2_tx.Init.Direction           = DMA_MEMORY_TO_PERIPH;  //de la memoria al USART_DR
    hdma_usart2_tx.Init.PeriphInc           = DMA_PINC_DISABLE;
    hdma_usart2_tx.Init.MemInc              = DMA_MINC_ENABLE;
    hdma_usart2_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart2_tx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    hdma_usart2_tx.Init.Mode                = DMA_NORMAL;
    hdma_usart2_tx.Init.Priority            = DMA_PRIORITY_LOW;      //recibir es más urgente que enviar
    hdma_usart2_tx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_usart2_tx) != HAL_OK) {   //DMA_SxCR: CHSEL = 4, DIR = 01, MINC, PL
        Error_Handler();
    }
    __HAL_LINKDMA(huart, hdmatx, hdma_usart2_tx);   //sin esta línea HAL_UART_Transmit_DMA() usaría un puntero NULL

    // NVIC
    //se habilitan el stream de RX, el stream de TX y la USART2 (IDLE, errores y fin de TX)
    HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn);
    HAL_NVIC_SetPriority(DMA1_Stream6_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(DMA1_Stream6_IRQn);
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
}

//La HAL llama este callback, dentro de una interrupción, cuando terminó un bloque por IDLE
//o por TC. Le entrega el bloque lleno a uart_loop() y sigue recibiendo en el otro, si está libre.
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if ((huart->Instance == USART2) &&
        (HAL_UARTEx_GetRxEventType(huart) != HAL_UART_RXEVENT_HT)) {  //el evento de half transfer se ignora
        uint8_t filled_index = rx_dma_index;                  //el bloque que se acaba de llenar
        uint8_t other_index = (uint8_t)(1U - filled_index);   //el otro bloque

        rx_block[filled_index].size = Size;
        rx_block[filled_index].ready = true;      //desde aquí el bloque es de uart_loop()
        if (!rx_block[other_index].ready) {
            rx_dma_index = other_index;           //el otro está libre, así que el DMA sigue en ese
            uart2_start_rx();
        } else {
            rx_paused = true;                     //los dos están ocupados, se pausa y uart_loop() la reinicia después
        }
    }
}

//La HAL llama este callback cuando el último byte salió de la USART2 (USART_SR: TC).
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        tx_busy = false;
    }
}

//La HAL llama este callback cuando la USART2 o sus DMA reportan un error (USART_SR: ORE, NF, FE, PE).
//En modo DMA cualquier error detiene la recepción, entonces se reinicia (menos si estaba pausada).
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        if (huart->gState == HAL_UART_STATE_READY) {
            tx_busy = false;                  //un error de transmisión también termina aquí
        }
        if (!rx_paused) {
            uart2_start_rx();
        }
    }
}

//---- Funciones privadas ------------------------------------------------------------

//Arranca una recepción por DMA en el bloque rx_dma_index, que termina con IDLE o cuando el
//bloque se llena. La HAL prende el evento de half transfer (HT) y nosotros lo apagamos.
static void uart2_start_rx(void)
{
    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_block[rx_dma_index].data,
                                     RX_BLOCK_SIZE) == HAL_OK) {   //USART_CR3: DMAR = 1; USART_CR1: IDLEIE = 1
        __HAL_DMA_DISABLE_IT(&hdma_usart2_rx, DMA_IT_HT);          //DMA_SxCR: HTIE = 0
    }
}

//Agrega bytes al texto que espera para ser enviado. Copia todo lo que quepa en tx_fill y,
//si se llena, espera a que el DMA termine el envío anterior y le pasa lo que hay, así queda
//espacio otra vez. Por eso sirve aunque el texto sea más grande que el buffer (como help).
static void uart2_send_bytes(const uint8_t *data, uint16_t length)
{
    while (length > 0U) {
        uint16_t room = (uint16_t)(TX_BUF_SIZE - tx_fill_len);   //lo que queda libre en tx_fill
        uint16_t chunk;

        if (room == 0U) {                     //tx_fill está lleno
            while (tx_busy) {
                //esperar: la interrupción de fin de transmisión pone tx_busy en false
            }
            uart2_flush();                    //le pasa tx_fill al DMA y lo deja vacío
            continue;
        }
        chunk = (length < room) ? length : room;
        memcpy(&tx_fill[tx_fill_len], data, chunk);   //copia el pedazo al final de lo que ya hay
        tx_fill_len = (uint16_t)(tx_fill_len + chunk);
        data += chunk;
        length = (uint16_t)(length - chunk);
    }
}

//Si el DMA está libre y hay texto esperando, lo copia a tx_dma_buf y arranca el DMA, así se
//puede seguir agregando texto en tx_fill mientras el DMA envía lo anterior.
static void uart2_flush(void)
{
    if ((!tx_busy) && (tx_fill_len > 0U)) {
        memcpy(tx_dma_buf, tx_fill, tx_fill_len);
        tx_busy = true;                          //se pone antes de arrancar porque el callback puede llegar muy rápido
        if (HAL_UART_Transmit_DMA(&huart2, tx_dma_buf, tx_fill_len) == HAL_OK) {   //USART_CR3: DMAT = 1
            tx_fill_len = 0U;                    //ya se le entregó al DMA, entonces tx_fill queda vacío
        } else {
            tx_busy = false;                     //no arrancó, se intenta otra vez en la próxima vuelta
        }
    }
}

//Agrega un byte a la línea que se está escribiendo y, si UART_ECHO es 1, lo devuelve al terminal.
//Enter (\r, \n o \r\n) termina la línea y llama a line_execute(). Retroceso borra la última letra.
static void line_add_byte(uint8_t new_byte)
{
    static uint8_t previous_byte = 0U;  //el byte anterior, para reconocer el \r\n

    if ((new_byte == '\n') && (previous_byte == '\r')) {
        previous_byte = new_byte;
        return;                                //es la segunda mitad de "\r\n" y ya se atendió con el \r
    }
    previous_byte = new_byte;

    if ((new_byte == '\r') || (new_byte == '\n')) {    //fin de línea
        uart_print("\r\n");
        line_execute();
        uart_print("> ");
    } else if ((new_byte == '\b') || (new_byte == 0x7FU)) {   //Retroceso: los terminales mandan BS (0x08) o DEL (0x7F)
        if (line_len > 0U) {
            line_len--;                        //se olvida la última letra
            uart_print("\b \b");               //y en pantalla: atrás, espacio encima y atrás otra vez
        }
    } else if (line_len < LINE_MAX_LEN) {
        line[line_len] = (char)new_byte;
        line_len++;
#if UART_ECHO
        uart2_send_bytes(&new_byte, 1U);       //echo
#endif
    } else {
        line_too_long = true;                  //sigue leyendo, pero la línea se va a rechazar
    }
}

//Convierte la línea terminada en un string de C, la pasa al parser y ejecuta el comando.
//Al final vacía la línea para la siguiente. Las líneas vacías se ignoran.
static void line_execute(void)
{
    cmd_t cmd;          //aquí el parser deja el comando y sus argumentos

    if (line_too_long) {
        uart_print("error: linea muy larga\r\n");
    } else {
        line[line_len] = '\0';                 //sin el '\0' las funciones de texto no saben dónde termina
        if (cmd_parse(line, &cmd)) {           //devuelve false si la línea está vacía
            commands_execute(&cmd);            //el comando imprime su propia respuesta
        }
    }
    line_len = 0U;            //va por fuera del if/else para que se limpie siempre
    line_too_long = false;
}
