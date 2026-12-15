/* Map032 / killer23 only: ordered player cells, never shortcut a corner
 * (loops she walks are cut, laser_chase_record).
 * The scripted approach ends at the laser corridor. No save-file changes. */
static struct { short x[256], y[256]; int count, next, head; } laser_chase_trail;
static void laser_chase_reset(void)
{
    memset(&laser_chase_trail,0,sizeof(laser_chase_trail));
    laser_chase_trail.next=-1;
}
static void laser_chase_record(int x,int y)
{
    int n=laser_chase_trail.count;
    if(n && laser_chase_trail.x[(laser_chase_trail.head+n-1)&255]==x && laser_chase_trail.y[(laser_chase_trail.head+n-1)&255]==y)return;
    if(n && abs(x-laser_chase_trail.x[(laser_chase_trail.head+n-1)&255])+abs(y-laser_chase_trail.y[(laser_chase_trail.head+n-1)&255])!=1) {
        laser_chase_reset();n=0;
    }
    /* Enri back on a cell of her trail still ahead of the killer: the loop
     * she walked since is cut off, so he comes straight on after her
     * instead of walking her detour (and turning back at its end). */
    {
        int j;
        for(j=laser_chase_trail.next<0?0:laser_chase_trail.next;j<n;++j)
            if(laser_chase_trail.x[(laser_chase_trail.head+j)&255]==x && laser_chase_trail.y[(laser_chase_trail.head+j)&255]==y) {
                laser_chase_trail.count=j+1;
                return;
            }
    }
    if(n==256) {
        laser_chase_trail.head=(laser_chase_trail.head+1)&255;
        n=255;
        if(laser_chase_trail.next>0)--laser_chase_trail.next;
    }
    laser_chase_trail.x[(laser_chase_trail.head+n)&255]=x;
    laser_chase_trail.y[(laser_chase_trail.head+n)&255]=y;
    laser_chase_trail.count=n+1;
}
/* Cells of the trail between the killer's next cell and Enri. */
static int laser_chase_gap(void)
{
    return laser_chase_trail.next < 0 ? 99 : laser_chase_trail.count - laser_chase_trail.next;
}

/* Map032 event 23, page 1: the approach ends at record 84, then 36
 * pursuit steps interleaved with two speed changes. Record 122 hands
 * control back to a fixed path through the boxes, even if Enri took
 * a different turn. Keep the last pursuit command active instead. */
static int laser_chase_index(int map, int id, int count, int index)
{
    if (map == 32 && id == 23 && count == 225 && index >= 122)
        return 121;
    return index;
}

/* Use the corridor's distance-based cadence on the way back too. */
static int laser_chase_pace(int frames)
{
    int gap = laser_chase_gap();
    if (gap >= 99) return frames;
    return gap <= 1 ? 16 : (gap <= 3 ? 12 : 8);
}

/* -1 means the original route has not reached the recorded trail yet. */
static int laser_chase_step(int x,int y)
{
    int i,dx,dy;
    if(laser_chase_trail.next<0) {
        for(i=0;i<laser_chase_trail.count;++i)
            if(laser_chase_trail.x[(laser_chase_trail.head+i)&255]==x && laser_chase_trail.y[(laser_chase_trail.head+i)&255]==y) {
                laser_chase_trail.next=i;break;
            }
        if(laser_chase_trail.next<0)return -1;
    }
    i=laser_chase_trail.next;
    while(i<laser_chase_trail.count && laser_chase_trail.x[(laser_chase_trail.head+i)&255]==x && laser_chase_trail.y[(laser_chase_trail.head+i)&255]==y)++i;
    laser_chase_trail.next=i;
    if(i==laser_chase_trail.count)return 0;
    dx=laser_chase_trail.x[(laser_chase_trail.head+i)&255]-x;dy=laser_chase_trail.y[(laser_chase_trail.head+i)&255]-y;
    /* A scripted displacement may detach the enemy: rejoin on a later move,
     * rather than walking diagonally or through an obstacle. */
    if(abs(dx)+abs(dy)!=1) {laser_chase_trail.next=-1;return -1;}
    return dx<0?2:(dx>0?3:(dy<0?4:1));
}
