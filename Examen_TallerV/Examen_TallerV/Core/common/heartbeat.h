/* Core/common/heartbeat.h */
/*
   ♥
  <3
*/
//Este archivo es la interfaz del heartbeat (pregunta 1): el LED de estado en PA5 que cambia
//cada 250 ms con la interrupción del TIM4. Desde afuera solo se puede iniciar.
//------------------------------------------------------------------------------------

#ifndef HEARTBEAT_H //Pregunta si HEARTBEAT_H todavía no se ha definido, para no incluir el archivo dos veces.
#define HEARTBEAT_H //Lo define, así la próxima vez se salta todo el archivo.

void heartbeat_init(void);   //configura PA5 y el TIM4, y arranca el parpadeo

#endif
