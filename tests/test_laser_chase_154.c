#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include "../runtime/laser_chase_trail.h"
int main(void) {
 laser_chase_reset();
 laser_chase_record(0,0);laser_chase_record(1,0);laser_chase_record(2,0);
 laser_chase_record(2,1);laser_chase_record(2,2);laser_chase_record(1,2);
 assert(laser_chase_step(0,0)==3); /* current player is left/down: no shortcut */
 assert(laser_chase_step(1,0)==3);
 assert(laser_chase_step(2,0)==1);
 assert(laser_chase_step(2,1)==1);
 assert(laser_chase_step(2,2)==2);
 assert(laser_chase_step(1,2)==0);
 laser_chase_record(0,2);assert(laser_chase_step(1,2)==2);
 laser_chase_record(20,20);assert(laser_chase_step(0,2)==-1);
 laser_chase_reset();
 for(int i=0;i<300;++i)laser_chase_record(i,0);
 assert(laser_chase_trail.count==256);
 assert(laser_chase_step(44,0)==3);
 laser_chase_reset();assert(laser_chase_step(44,0)==-1);
 /* No re-entry into the scripted return path, even after long chases. */
 for(int i=0;i<122;i++)assert(laser_chase_index(32,23,225,i)==i);
 for(int i=122;i<512;i++)assert(laser_chase_index(32,23,225,i)==121);
 assert(laser_chase_index(33,23,225,122)==122);
 assert(laser_chase_index(32,22,225,122)==122);
 assert(laser_chase_index(32,23,224,122)==122);
 assert(laser_chase_pace(32)==32);
 laser_chase_record(31,15);laser_chase_record(31,16);laser_chase_record(31,17);
 laser_chase_record(31,16);laser_chase_record(30,16);
 assert(laser_chase_step(31,15)==1);
 assert(laser_chase_step(31,16)==2);
 assert(laser_chase_pace(8)==16);
 laser_chase_record(29,16);assert(laser_chase_pace(8)==12);
 laser_chase_record(28,16);laser_chase_record(27,16);
 for(int i=0;i<240;i++)assert(laser_chase_pace(16)==8);
 return 0;
}
