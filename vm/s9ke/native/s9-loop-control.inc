/* S9KE Do/Loop control, measured by the ISA suite and lifecycle fragments.
 * The slots below are interpreter state. Stack ownership, return checks and
 * address fences bound unmeasured control flow; they are not chip registers.
 * Include after the core's pc/io/status declarations and fail().
 */
static struct {
 uint32_t body, end, resume_pc, closed_step;
 uint16_t owner_sp, resume_sp;
 uint8_t remaining, suspended, loaded_count, closed;
} loop_control[2];

static void loop_control_reset(void){
 loop_control[0].remaining=loop_control[1].remaining=0;
 loop_control[0].closed=loop_control[1].closed=0;
}

static int loop_control_active(void){
 return loop_control[0].remaining || loop_control[1].remaining;
}

/* Host PC changes also serve as interrupt entry in some VM adapters. */
static int loop_control_guard_transfer(uint32_t at){
 if(!loop_control_active())return 0;
 fail(S9_UNSUPPORTED,at);
 return 1;
}

static void loop_control_do(unsigned slot,unsigned count){
 if(loop_control[0].suspended && loop_control[0].remaining)goto unsupported;
 if(loop_control[1].suspended && loop_control[1].remaining)goto unsupported;
 if((pc^last_pc)>>16)goto unsupported;
 /* Only adjacent same-frame Do0 replacement has a physical capture. */
 if(loop_control[slot].remaining &&
    (slot!=0 || last_pc!=loop_control[slot].body ||
     loop_control[slot].end!=UINT32_MAX || io[0x18]!=loop_control[slot].owner_sp))
  goto unsupported;
 /* Real Do0/Do1 captures: immediately rearming a just-closed slot
  * reuses its loaded count. A single intervening NOP reloads normally. */
 uint8_t loaded=(uint8_t)(count+1u);
 if(loop_control[slot].closed && steps==loop_control[slot].closed_step+1u &&
    last_pc==loop_control[slot].end+1u && io[0x18]==loop_control[slot].owner_sp)
  loaded=loop_control[slot].loaded_count;
 loop_control[slot].body=pc;
 loop_control[slot].end=UINT32_MAX;
 loop_control[slot].owner_sp=io[0x18];
 loop_control[slot].remaining=loop_control[slot].loaded_count=loaded;
 loop_control[slot].closed=0;
 loop_control[slot].suspended=0;
 return;
unsupported:
 fail(S9_UNSUPPORTED,last_pc);
}

static void loop_control_end(unsigned slot){
 if(!loop_control[slot].remaining || loop_control[slot].suspended ||
    io[0x18]!=loop_control[slot].owner_sp ||
    (loop_control[slot].end!=UINT32_MAX && last_pc!=loop_control[slot].end)){
  fail(S9_UNSUPPORTED,last_pc);
  return;
 }
 loop_control[slot].end=last_pc;
 if(--loop_control[slot].remaining)pc=loop_control[slot].body;
 else{
  loop_control[slot].closed=1;
  loop_control[slot].closed_step=steps;
 }
}

/* A balanced guest call borrows no loop state. Resume a caller's slots only
 * through its exact return frame. A callee cannot arm or use a suspended slot.
 */
static void loop_control_call(uint16_t caller_sp,uint32_t return_pc){
 for(unsigned i=0;i<2;i++)if(loop_control[i].remaining && !loop_control[i].suspended){
  loop_control[i].resume_pc=return_pc;
  loop_control[i].resume_sp=caller_sp;
  loop_control[i].suspended=1;
 }
}

static void loop_control_return(void){
 for(unsigned i=0;i<2;i++)if(loop_control[i].remaining){
  if(loop_control[i].suspended){
   if(io[0x18]>loop_control[i].resume_sp)continue; /* deeper callee */
   if(io[0x18]!=loop_control[i].resume_sp || pc!=loop_control[i].resume_pc){
    fail(S9_UNSUPPORTED,last_pc);
    return;
   }
   loop_control[i].suspended=0;
  }else{
   if(io[0x18]>=loop_control[i].owner_sp){
    fail(S9_UNSUPPORTED,last_pc);
    return;
   }
   /* A returned-from slot cannot be resumed; a new Do can arm it. */
   loop_control[i].remaining=0;
  }
 }
}

static void loop_control_check_pc(void){
 for(unsigned i=0;i<2;i++)if(loop_control[i].remaining && !loop_control[i].suspended){
  if(((pc^loop_control[i].body)>>16) || pc<loop_control[i].body || pc>loop_control[i].end){
   fail(S9_UNSUPPORTED,last_pc);
   return;
  }
 }
}
