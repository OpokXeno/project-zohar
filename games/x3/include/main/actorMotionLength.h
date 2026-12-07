/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_ACTORMOTIONLENGTH_H
#define INCLUDE_MAIN_ACTORMOTIONLENGTH_H

/* The part of an actor that holds its two motion sets, its local matrix and its joint matrix table. */
struct ActorMotionView;

int x3_actorMotionLength(struct ActorMotionView *playback, unsigned int slotIndex);
float x3_actorMotionBlendTime(struct ActorMotionView *playback, unsigned int slotIndex);

#endif /* INCLUDE_MAIN_ACTORMOTIONLENGTH_H */
