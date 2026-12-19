// Coordinates use the actual Rack panel grid. Positive numbers put the pin on the right.
const modules={
 plate:{width:30,exercise:"Put Plate between two SEND banks. Right-click it, choose Accent and select Yellow. Save and reopen the patch. The yellow divider stays in place without changing the signals.",
 steps:[[10,46,10,305,1,"Accent","Mark a boundary","Right-click Plate and choose Accent. Choose a preset or type a hex color such as #6491FF in the custom field.","Default adapts the blue to the panel theme. Your custom color stays fixed."]]},
 session:{width:210,exercise:"With the other musicians’ agreement, select BAR and press RUN once. At 120 BPM the display advances every half second. Count four beats between BAR pulses and four bars between PHRASE pulses. Press RUN again to stop.",
 steps:[
 [131,10,64,23,1,"LOC / LAN / LOCKED","Join the room","Click LOC OFF for localhost or LAN OFF for the selected private adapter. Click the active status for Lock session or Disconnect.","RX counts sources by artist. Enable Ableton Link separately for shared transport."],
 [7,47,196,46,-1,"Artist and position","Read the transport","Click this display to name the artist. The left digits show tempo in BPM. On the right, 01.1.1 means phrase one, bar one, beat one.","STOP is idle. ARMED waits for the selected boundary. PLAY means this instance is running."],
 [7,94,196,22,1,"Beat strip","Follow the phrase","Each segment is a quarter note. Each group of four is a bar. The brighter first segment of each group marks the downbeat.","The moving light wraps after 16 beats. At 120 BPM a full pass takes eight seconds."],
 [7,123,106,38,-1,"RUN","Start or stop together","Press the round button or send a rising edge of at least 1 V to the left input. RUN controls local playback and shares it only with Ableton Link sync enabled. A second press cancels a pending start or stops playback.","Joining a running set? Connect and wait for PLAY. Pressing RUN can stop everyone."],
 [7,161,106,38,-1,"RST","Return to beat one","Tap RST or trigger the adjacent input. During playback all participants return to 1.1.1 on the next beat with at least 50 ms of lead time.","While stopped, RST emits a pulse and leaves RUN low."],
 [7,199,106,56,-1,"TEMPO / BPM","Change the shared tempo","Tap minus or plus to change the tempo by one BPM. The buttons cover 20–300 BPM.","Every participant follows the change. Agree on a tempo operator before the set."],
 [7,255,106,58,-1,"LAUNCH","Choose when to enter","Set the switch to BEAT, BAR or PHRASE before connecting. BAR is the default. A late arrival waits locally while the other performers continue.","At 120 BPM the three intervals are 0.5, 2 and 8 seconds."],
 [7,313,106,38,-1,"LINK / RX","Check the two connections","LINK OFF means the clock is local. With sync on, LINK counts other Ableton Link participants. RX counts remote Signal Cult Link connections for receiving channels.","With one partner expect RX 1. Both must opt into sync for LINK 1. LINK 1 and RX 0 means you may share tempo without any incoming channels."],
 [119,123,84,38,1,"CLK","Clock a sequencer","Patch this output to a clock input expecting one pulse per quarter note. Each pulse reaches 10 V for 1 ms.","At 120 BPM the pulses are 500 ms apart. Use this local clock on each computer."],
 [119,161,84,38,1,"BAR","Mark each downbeat","This output pulses at the start of every four-beat bar. Use it to retrigger movement or accent the first beat.","Look for a 10 V, 1 ms pulse on beats 1, 5, 9 and 13 of the phrase."],
 [119,199,84,38,1,"PHRASE","Advance a scene","Patch this output to a scene sequencer. It sends a 10 V pulse for 1 ms at the start of each four-bar phrase.","The pulse coincides with the first light on the beat strip."],
 [119,237,84,38,1,"RUN output","Follow local playback","This gate stays at 10 V throughout PLAY. Use it to enable a process that should follow local playback.","It stays at 0 V during STOP and ARMED. The left RUN input expects a trigger."],
 [119,275,84,38,1,"RST output","Reset a downstream module","This jack emits 10 V for 1 ms at launch, local entry or reset. Patch it to the reset input of a sequencer.","Reset and clock can arrive in the same processing frame. Check the first step before going on stage."],
 [119,313,84,38,1,"PHASE","Drive continuous motion","This ramp rises from 0 to just below 10 V over each beat, then returns to zero. Patch it to a rotation or scan control.","The ramp rests at 0 V while the transport is inactive."]
 ]},
 send:{width:180,exercise:"Connect session PHASE to input 1 and CLK to input 2. Choose CV and TRIG respectively. Start playback. The first reading should rise and reset while the second row flashes on each beat.",
 steps:[
 [89,10,77,23,1,"Bank name","Name this group","Click Rhythm, enter a name and press Enter. Each send publishes eight channels under that bank name.","A rename preserves the bank ID. Duplicating the module creates a separate bank."],
 [8,47,40,38,-1,"Input jacks","Patch a local source","Use the left jack in each row. Each jack reads up to 16 independent voltages. All voices use the type you choose for this row.","An unplugged jack shows two dashes. A connected 0 V signal shows a value."],
 [49,47,123,38,1,"CV","Send a changing voltage","Click the first row to edit its name or type. Choose CV for a ramp, envelope or LFO. Positive and negative voltages pass through.","A mono reading is in volts. POLY 16 means sixteen CV values share this cable. Updates are at least 8 ms apart, so use TRIG for short pulses."],
 [7,85,166,38,-1,"TRIG","Capture a hit","Choose TRIG for a kick or clock event. A rising edge counts once. The receiver generates a 10 V pulse lasting 1 ms.","The activity light holds for about 120 ms so short hits remain visible."],
 [7,123,166,38,1,"GATE","Hold a state","Use GATE when the release matters. Patch a fill gate here to keep a visual layer active until the fill ends.","The readout switches between HIGH and LOW. The receiver outputs 10 V or 0 V."],
 [7,161,166,38,-1,"V/OCT","Share a pitch","Send a single pitch or a chord with up to 16 voices. Route its gates separately in matching order. Choose V/OCT so the receiver can identify the signal.","Values are sent without smoothing or scale quantization. One volt represents one octave."],
 [7,199,166,38,1,"Channel name","Make a label easy to find","Click a row, type the channel name and press Enter. Use up to 48 UTF-8 bytes. Long labels wrap to two lines.","Hover to read the full name. The receiver keeps its route when you rename the channel."],
 [7,237,166,38,-1,"Activity","Read the input","The dot responds to any active voice on this input. A triggered row briefly reads TRIG and returns to READY. The empty Snare input here has no cable.","Activity confirms a local signal. Check RX on the other computer to confirm a connection."],
 [7,275,166,38,1,"Rows 5–8","Change a default type","The four default types repeat in the lower half. Row 7 starts as GATE. Click it and select TRIG if you only need the start of each hit.","A type change affects everyone subscribed to that channel."],
 [7,313,166,38,-1,"Channel 8","Expand the setup","The last row works independently of the others. Beyond eight cables, add another send and give it a distinct bank name.","An artist can publish several banks. Each appears separately in the receiving artist’s source menu."]
 ]},
 receive:{width:180,exercise:"With a live source on output 1, route that same channel to output 2. Click M on output 1. Only the first jack should fall to 0 V. Click MUTE again to restore the signal.",
 steps:[
 [115,9,52,25,1,"ALL 8","Route a complete bank","Click ALL 8 and choose an artist and a SEND. Inputs 1–8 map to outputs 1–8 in order, preserving the voices on each cable.","This replaces all eight assignments on this module. Existing mutes stay in place."],
 [7,47,99,38,-1,"Assigned source","Identify a channel","The large text names the channel. The smaller line identifies its artist and bank. Here Filter envelope belongs to Keys / Chords.","Choose Disconnected to see OFFLINE replace the signal type while the saved route stays in place."],
 [106,85,25,38,1,"M / MUTE","Mute one output","Click M to force all voices of the second output to 0 V. Click MUTE to restore it. This change is local and is saved with the patch.","A muted V/OCT output still represents a pitch. Mute the gate or audio path to silence a voice."],
 [7,123,99,38,-1,"OFFLINE","Keep a missing route","The third row shows CV x16 for sixteen voltages. It remembers Velocity even when Keys is absent. After a disconnect is detected the jack returns to 0 V.","The original artist and SEND IDs restore the connection. A gate that is still high can return immediately."],
 [7,161,99,38,-1,"Select source","Assign one output","Click Select source. Choose an artist, a SEND bank and a channel. Each row can receive from a different artist.","A free row has no route. An OFFLINE row already has one."],
 [132,199,41,38,1,"Output jacks","Use the received signal","Each right jack automatically follows its source from 1 to 16 voices. CV and pitch carry voltages. Gates use 0 or 10 V. Triggers last 1 ms at 10 V.","Check the selected signal type before patching a new destination."],
 [7,237,99,38,-1,"Duplicate a route","Feed several destinations","Select the same remote source on multiple rows to give each destination its own mute. Another receive module can use the same source too.","Changing a local route leaves the original SEND and other listeners untouched."],
 [106,275,25,38,1,"Activity dot","Check for activity","The dot above M indicates activity on an available, unmuted output. A steady 0 V can leave the light dark even with a valid connection.","Check the source label and MUTE state before diagnosing a network problem."],
 [7,313,99,38,-1,"Disconnect","Clear a route","Click an assigned row and choose Disconnect to clear just that route. Under ALL 8, Disconnect clears the whole module.","To silence an output temporarily while keeping its source, use M instead."]
 ]}
};
const captures=@@CAPTURES@@;
const panelNotes={
 plate:{connected:'The divider works without a session.',disconnected:''},
 session:{
  connected:'Keys is connected. RX reads 1 and the clock is local (LINK OFF).',
  disconnected:'Keys has left. RX reads 0. LOC stays on and local playback continues.'
 },
 send:{
  connected:'Input 5 shows POLY 16 from Keys via receive output 3. Cables are hidden.',
  disconnected:'Keys has left. Receive output 3 drops to 0 V, so input 5 reads +0.00 V. Local phase continues.'
 },
 receive:{
  connected:'Rows 1–3 show CV, TRIG and CV x16 from Keys. Row 2 is muted.',
  disconnected:'Rows 1–3 show OFFLINE. The saved routes and the mute on row 2 remain in place.'
 }
};
function moduleTour(id,{width,steps,exercise}){
 const section=document.createElement('section');
 section.className='walk';
 section.innerHTML=`
 <div class="tools options"><div role="group" aria-label="Panel display"><button class="hide">Hide pins</button><button class="zoom">Enlarge +</button></div></div>
 <div class="status" aria-live="polite"><span>${panelNotes[id].connected}</span><span>${panelNotes[id].disconnected}</span></div>
 <div class="layout">
  <div class="viewport"><div class="rail"><div class="face"><img alt="${id} in VCV Rack, full front panel" draggable="false"></div></div></div>
  <div class="readout"><div class="info" aria-live="polite">
   <small></small><h2></h2><p></p><p class="tip"></p>
   <div class="row"><button class="prior" aria-label="Previous control">←</button><span></span><button class="after" aria-label="Next control">→</button></div>
  </div><div class="index" aria-label="Control index"></div></div>
 </div>
 <div class="note"><h3>Try it in Rack</h3><p>${exercise}</p></div>`;
 document.querySelector('#'+id+' .intro').after(section);
 const find=q=>section.querySelector(q);
 const face=find('.face'),image=find('img'),rail=find('.rail');
 rail.style.setProperty('--panel',width*1.52+'px');
 face.style.aspectRatio=width+'/380';
 const state={theme:'dark',peer:'connected'};
 function showPanel(){
  const {theme,peer}=state;
  const offline=peer==='disconnected';
  image.src=captures[id][offline?(theme==='dark'?'offline-dark':'offline'):theme];
  image.alt=id+' in VCV Rack, '+theme+' panel, Keys '+peer;
  section.classList.toggle('lost',offline);
 }
 panelOptions(section,state,showPanel);
 if(id==='plate') section.querySelector('[data-peer]').parentElement.remove();
 showPanel();
 let selected=0;
 const marks=[],items=[];
 function choose(index,reveal=true) {
  selected=(index+steps.length)%steps.length;
  const [,,,,,label,title,what,watch]=steps[selected];
  if(reveal) {section.classList.remove('bare');find('.hide').textContent='Hide pins'}
  marks.forEach((m,i)=>{
   for(const el of [m,items[i]]) el.setAttribute('aria-pressed',String(i===selected));
  });
  find('small').textContent=String(selected+1).padStart(2,'0')+' / '+label;
  find('h2').textContent=title;
  find('.info p').textContent=what;
  find('.tip').textContent=watch;
  find('.row span').textContent=(selected+1)+' / '+steps.length;
  if(reveal && section.classList.contains('large')) marks[selected].scrollIntoView({block:'nearest',inline:'nearest'});
 }
 steps.forEach(([x,y,w,h,side,label],i)=>{
  const pin=document.createElement('button'),item=document.createElement('button');
  pin.className='mark '+(side<0?'west':'east');
  Object.assign(pin.style,{left:x/width*100+'%',top:y/380*100+'%',width:w/width*100+'%',height:h/380*100+'%'});
  const no=document.createElement('span');
  no.textContent=i+1;
  no.style[side<0?'right':'left']='calc(100% + '+(side<0?x:width-w-x)/w*100+'% + 5px)';
  pin.append(no);
  pin.title=label;
  pin.setAttribute('aria-label',(i+1)+' · '+label);
  item.textContent=label; item.prepend(no.cloneNode(true));
  pin.onclick=item.onclick=()=>choose(i);
  face.append(pin);find('.index').append(item);
  marks.push(pin);items.push(item);
 });
 find('.prior').onclick=()=>choose(selected-1);
 find('.after').onclick=()=>choose(selected+1);
 find('.hide').onclick=e=>{
  e.target.textContent=section.classList.toggle('bare')?'Show pins':'Hide pins';
 };
 find('.zoom').onclick=e=>{
  const large=section.classList.toggle('large');
  rail.style.setProperty('--panel',width*(large?2.45:1.52)+'px');
  e.target.textContent=large?'Fit panel':'Enlarge +';
  if(large) marks[selected].scrollIntoView({block:'nearest',inline:'nearest'});
 };
 choose(0,false);
}
Object.entries(modules).forEach(([id,data])=>moduleTour(id,data));
