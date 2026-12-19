const {chromium}=require('playwright');
const {pathToFileURL}=require('node:url');
const path=require('node:path');
const assert=require('node:assert/strict');
(async()=>{
 const browser=await chromium.launch({headless:true});
 try {
 const p=await browser.newPage({offline:true});
 p.setDefaultTimeout(4000);
 const errors=[];
 p.on('pageerror',e=>errors.push(e.message));
 p.on('request',req=>{if(/^https?:/.test(req.url()))errors.push(req.url())});
 const url=pathToFileURL(path.resolve('Signal Cult Link.html')).href;
 await p.goto(url);
 assert.equal(await p.locator('html').getAttribute('lang'),'en');
 assert.equal(await p.locator('#search').getAttribute('placeholder'),'Search chapters');
 await p.evaluate(()=>document.fonts.ready);
 assert.equal(await p.locator('nav a').count(),12);
 assert.equal(await p.locator('.rack button').count(),15);
 const states=[['theme','dark','connected'],['peer','dark','disconnected'],['theme','light','disconnected'],['peer','light','connected'],['theme','dark','connected']];
 for(const width of [1440,390,768,1152]){
  await p.setViewportSize({width,height:900});
  for(const a of await p.locator('nav a').all()){
   await a.click();
   const id=await a.getAttribute('href');
   await p.locator(id).waitFor({state:'visible'});
   assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),width+' '+id);
   if(id==='#lan' || id==='#poly'){
    for(const lang of ['de','en']){
     await p.locator(id+' a[lang='+lang+']').click();
     const section=p.locator(id+' section[lang='+lang+']');
     await section.locator('h1').waitFor();
     assert.equal(await p.locator(id+' section:visible').getAttribute('lang'),lang);
     assert.equal(await section.locator('h2').count(),id==='#lan'?8:5);
     if(id==='#lan'){
      const download=section.locator('a[href$="-LAN16.zip"]');
      assert.equal(await download.getAttribute('href'),'https://github.com/rewired/signal-cult-link-vcv/releases/download/v0.0.4/SignalCultLink-0.0.4-LAN16.zip');
      assert(await download.isVisible());
      for(const role of ['A','B'])assert((await section.innerText()).includes('LAN16 - PC '+role+'.vcv'));
      await section.locator('summary').click();
      assert(await section.locator('details h2').first().isVisible());
      await section.locator('summary').click();
     }
     assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
    }
   }
   if(id==='#plate'){
    const walk=p.locator('#plate .walk');
    assert.equal(await walk.locator('.mark').count(),1);
    for(const theme of ['dark','light']){
     await walk.locator('[data-theme='+theme+']').click();
     await walk.locator('img').evaluate(i=>i.decode());
     await walk.locator('.mark span').click();
     assert.equal(await walk.locator('.index button').getAttribute('aria-pressed'),'true');
    }
   }
   if(['#session','#send','#receive'].includes(id)){
    const walk=p.locator(id+' .walk');
    const marks=walk.locator('.mark'),img=walk.locator('img');
    const count=await marks.count();
    assert.equal(count,{'#session':14,'#send':10,'#receive':9}[id]);
    await img.evaluate(i=>i.decode());
    if(width===1440 || width===390)await p.screenshot({path:'build/'+id.slice(1)+'-'+width+'.png'});
    const images=new Set();
    const panelTop=()=>walk.locator('.layout').evaluate(el=>el.getBoundingClientRect().top+scrollY);
    const start=await panelTop();
    for(const [key,theme,peer] of states){
     await walk.locator('[data-'+key+'="'+(key==='theme'?theme:peer)+'"]').click();
     await img.evaluate(i=>i.decode());
     assert.equal(await walk.locator('[data-theme][aria-pressed=true]').getAttribute('data-theme'),theme);
     assert.equal(await walk.locator('[data-peer][aria-pressed=true]').getAttribute('data-peer'),peer);
     images.add(await img.getAttribute('src'));
     assert(Math.abs(await panelTop()-start)<1,id+' panel shifted at '+width);
     if(width===1440 && peer==='disconnected' && theme==='dark')await p.screenshot({path:'build/'+id.slice(1)+'-offline.png'});
     assert.equal(await img.evaluate(i=>i.naturalHeight),760);
     const bad=await walk.evaluate(el=>{
      const vp=el.querySelector('.viewport').getBoundingClientRect();
      return [...el.querySelectorAll('.mark span')].filter(s=>{
       const b=s.getBoundingClientRect(),at=document.elementFromPoint(b.x+b.width/2,b.y+b.height/2);
       return b.left<vp.left || b.right>vp.right || (b.top>0 && b.bottom<innerHeight && at!==s);
      }).map(s=>s.textContent);
     });
     assert.deepEqual(bad,[],id+' pin positions '+width);
     if((width===1440 || width===390) && peer==='disconnected')for(let k=0;k<count;k++){
      await marks.nth(k).locator('span').click();
      assert.equal(await walk.locator('.index button').nth(k).getAttribute('aria-pressed'),'true');
      assert((await walk.locator('small').innerText()).includes(await marks.nth(k).getAttribute('title')));
     }
    }
    assert.equal(images.size,4);
    await walk.locator('.hide').click();assert.equal(await walk.locator('.mark:visible').count(),0);
    await walk.locator('.hide').click();
    await walk.locator('.zoom').click();
    await walk.locator('.index button').last().click();
    await walk.locator('[data-peer=disconnected]').click();
    assert.equal(await marks.last().getAttribute('aria-pressed'),'true');
    assert(await walk.evaluate(el=>el.classList.contains('large')));
    await walk.locator('[data-peer=connected]').click();
    await walk.locator('.after').click();
    assert.equal(await marks.first().getAttribute('aria-pressed'),'true');
    await walk.locator('.prior').click();
    assert.equal(await marks.last().getAttribute('aria-pressed'),'true');
    await walk.locator('.zoom').click();
    await walk.locator('.index button').first().click();
   }
   if(id==='#tour'){
    const images=new Set();
    const top=await p.locator('.rack').evaluate(el=>el.getBoundingClientRect().top+scrollY);
    for(const [key,theme,peer] of states){
     await p.click('#tour [data-'+key+'="'+(key==='theme'?theme:peer)+'"]');
     await p.locator('#shot').evaluate(img=>img.decode());
     assert.equal(await p.locator('#tour [data-theme][aria-pressed=true]').getAttribute('data-theme'),theme);
     assert.equal(await p.locator('#tour [data-peer][aria-pressed=true]').getAttribute('data-peer'),peer);
     images.add(await p.locator('#shot').getAttribute('src'));
     assert(Math.abs(await p.locator('.rack').evaluate(el=>el.getBoundingClientRect().top+scrollY)-top)<1);
     assert.equal(await p.locator('.zone:visible').count(),peer==='disconnected'?3:0);
     if(peer==='disconnected'){
      if(width===1440 || width===390)await p.screenshot({path:'build/loss-'+theme+'-'+width+'.png'});
      for(const [i,t] of ['The other artist left','Three routes went offline','The voltage fell to zero'].entries()){
       await p.locator('#loss a').nth(i).click();
       assert.equal(await p.locator('#control').innerText(),t);
      }
     }
    }
    assert.equal(images.size,4);
    await p.evaluate(()=>scrollTo(0,0));
    if(width===1440 || width===390)await p.screenshot({path:'build/guide-'+width+'.png'});
   }
  }
 }
 await p.goto(url+'#poly-de');
 await p.reload();
 await p.locator('#poly section[lang=de] h1').waitFor();
 assert((await p.locator('#poly section:visible').innerText()).includes('128 unabhängige Werte'));
 await p.goto(url+'#lan-de');
 await p.reload();
 await p.locator('#lan section[lang=de] h1').waitFor();
 await p.goto(url+'#tour');
 for(const b of await p.locator('.rack button').all()){
  await b.click();
  const t=await p.locator('#control').innerText();
  assert((await b.getAttribute('aria-label')).endsWith(t));
 }
 await p.click('#next');assert.equal(await p.locator('#counter').innerText(),'1 / 15');
 await p.click('#prev');assert.equal(await p.locator('#counter').innerText(),'15 / 15');
 await p.fill('#search','heartbeat');await p.press('#search','Enter');await p.locator('#tech').waitFor({state:'visible'});
 await p.press('#search','Escape');assert.equal(await p.locator('nav a:visible').count(),12);
 assert.deepEqual(errors,[]);
 console.log('Offline guide passed: 12 chapters, 15 overview controls, 34 module controls, 18 images, 4 theme/connection states, 4 widths, search');
 }finally{await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});

