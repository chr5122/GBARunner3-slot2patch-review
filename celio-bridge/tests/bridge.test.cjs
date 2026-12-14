const {test} = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const path = require("node:path");

// Exercise the actual bridge handlers with the two network boundaries replaced.
function setup() {
  const frames = [];
  const source = fs.readFileSync(path.join(__dirname,"../celio_udp_bridge.mjs"), "utf8");
  const sandbox = {
    Buffer, crypto: require('node:crypto'), console: {log(){}},
    process: {argv:["node","test","--local"],on(){}},
    setInterval(){}, setTimeout(){}, clearTimeout(){},
    dgram:{createSocket:()=>({on(){},bind(){},send(buf){frames.push(buf)}})}
  };
  vm.createContext(sandbox);
  vm.runInContext(source.replace(/^import .*$/gm,""), sandbox);
  vm.runInContext(`
    dsUdpAddr={address:'test',port:1}; dsId=100; mySeat=0; chooseBridgeId();
    dsPhase='established'; celioPhase='linked'; dsLinkEpoch=1;
    peerCmdQueue.push([7,0,0,0,0,0,0,0],[8,0,0,0,0,0,0,0]);
  `,sandbox);
  const send=(n,len=5)=>sandbox.handleWireFromDs({type:4,sender:100,recipient:1,length:len,words:[n,...Array(len-1).fill(0)]});
  return {frames, send, seq:()=>frames.map(b=>b.readUInt32LE(36)), sandbox};
}
test("100 ordered rounds send exactly 100 frames",()=>{
  const {send,seq}=setup();
  for(let i=1;i<=100;i++) send(i);
  assert.deepEqual(seq(),Array.from({length:100},(_,i)=>i+1));
});
test("a real retry sends one cached reply without consuming the next command",()=>{
  const {send,seq,frames}=setup();
  send(1); send(1); send(0x80000001); send(2);
  assert.deepEqual(seq(),[1,0x80000001,2]);
  assert.deepEqual(frames.map(b=>b.readUInt32LE(40)),[7,7,8]);
});
test("out-of-order and piggyback recovery send each newly unblocked frame once",()=>{
  const {send,seq}=setup();
  send(2); send(2); assert.deepEqual(seq(),[]);
  send(1); send(4,9); assert.deepEqual(seq(),[1,2,3,4]);
});
test("invalid and expired rounds cannot drive unbounded catch-up",()=>{
  const {send,seq}=setup();
  send(0); send(4096); assert.equal(seq().length,0);
  for(let n=1;n<=35;n++)send(n);
  send(1); assert.equal(seq().length,35);
});
test("a delayed Leave from a previous link cannot reset a new link twice",()=>{
  const {sandbox,send,seq}=setup();
  const leave={type:5,sender:100,recipient:1,seq:55,length:0,words:[]};
  sandbox.handleWireFromDs(leave);
  vm.runInContext("dsPhase='established';dsLinkEpoch++;",sandbox);
  send(1); sandbox.handleWireFromDs(leave); send(2);
  assert.deepEqual(seq(),[1,2]);
});

// Drive the same Socket.IO handlers as production. Control callback order and
// clocks explicitly so a late status, a retry and a new cable session can race.
function handshake(seat=0) {
  const callbacks={},timers=[],ticks=[],sent=[],udp=[],logs=[];
  const socket={
    on(key,fn){callbacks[key]=fn;}, timeout(ms){this.ms=ms;return this;},
    emit(event,body,ack){assert.equal(this.ms,event==="deviceData"?1000:2000);sent.push({event,body,ack});}
  };
  const env={Buffer,crypto:require('node:crypto'),console:{log(line){logs.push(line);}},
    process:{argv:['node','test','--local'],on(){}},
    setInterval(fn,ms){if(ms===150)ticks.push(fn);},
    setTimeout(fn,ms){const t={fn,ms};timers.push(t);return t;},
    clearTimeout(t){const i=timers.indexOf(t);if(i>=0)timers.splice(i,1);},
    io:()=>socket,dgram:{createSocket:()=>({on(){},bind(){},send(buf){udp.push(buf.readUInt32LE(20));}})}};
  vm.createContext(env);
  const run=src=>vm.runInContext(src,env);
  run(fs.readFileSync(path.join(__dirname,'../celio_udp_bridge.mjs'),'utf8').replace(/^import .*$/gm,''));
  run("dsUdpAddr={address:'test',port:1};startCelio()");
  let uuid=0,seq=0;
  const cmd=(command,args)=>callbacks.deviceCommand({command,uuid:String(++uuid),args});
  const wire=(type,...words)=>env.handleWireFromDs({seq:++seq,type,sender:100,
    recipient:type===1?0:seat===0?1:0x10010,length:words.length,words});
  const adv=()=>wire(1,0x52534c4b,2);
  const status=code=>sent.filter(s=>s.body.linkStatus===code);
  const data=()=>sent.filter(s=>s.event==='deviceData');
  const timer=ms=>{const idx=timers.findIndex(t=>t.ms===ms);assert.ok(idx>=0,'timer '+ms);timers.splice(idx,1)[0].fn();};
  const start=()=>cmd(18);
  const link=()=>{adv();start();wire(3);wire(4,0x5253474f);};
  callbacks.partyReady({uuid:'party'});
  cmd(16,{playerIndex:seat,playerCount:2});
  return {adv,wire,cmd,start,link,udp,logs,run,callbacks,status,timer,data,tick:ticks[0]};
}

test('master waits for Celio barrier, retries Join and requires a real Joined',()=>{
  const h=handshake();
  h.adv(); h.adv(); h.tick();
  assert.equal(h.status(0xff03).length,1);
  h.wire(3); h.wire(4,0x5253474f);
  assert.deepEqual(h.udp,[]);
  assert.ok(!h.logs.includes('[g3hs] confirm'));
  h.start();
  assert.deepEqual(h.udp,[2]);
  h.run('lastJoinAt -= 200'); h.tick();
  assert.deepEqual(h.udp,[2,2]);
  h.wire(3); h.wire(3);
  assert.equal(h.logs.filter(l=>l==='[g3hs] confirm').length,1);
  assert.equal(h.status(0xff05).length,0);
  h.wire(4,0x5253474f);
  assert.equal(h.status(0xff05).length,1);
});

test('slave does not prompt for A; early ConnectLink and lost Joined recover',()=>{
  const h=handshake(1);
  h.adv(); h.tick(); h.wire(2);
  assert.deepEqual(h.udp,[]);
  h.start(); h.tick(); h.cmd(19); h.wire(2);
  assert.deepEqual(h.udp,[1,3,4]);
  h.wire(2); h.tick();
  assert.deepEqual(h.udp,[1,3,4,3,4]);
  assert.equal(h.status(0xff05).length,1);
  assert.ok(h.logs.includes('[g3hs] wait_master'));
  assert.ok(!h.logs.includes('[g3hs] confirm'));
});

test('lost LinkConnected ACK: same UUID, at most one flush after 80ms',()=>{
  const h=handshake(); h.link();
  h.wire(4,1,9,0,0,0);
  h.status(0xff05)[0].ack(Error('timeout')); h.timer(200);
  const [first,second]=h.status(0xff05);
  assert.equal(second.body.uuid,first.body.uuid);
  second.ack(null,true);
  assert.equal(h.data().length,0);
  assert.ok(!h.logs.includes('[g3hs] linked'));
  h.timer(80);
  assert.equal(h.data().length,1);
  assert.equal(h.data()[0].body[0].data[1],9);
  assert.ok(h.logs.includes('[g3hs] linked'));
});

test('three failed confirms or explicit rejection stop, never show linked',()=>{
  for(const reject of [false,true]){
    const h=handshake(); h.link();
    if(reject) h.status(0xff05)[0].ack(null,false);
    else for(let i=0;i<3;i++){
      h.status(0xff05)[i].ack(Error('timeout'));
      if(i<2)h.timer(200*(i+1));
    }
    h.wire(4,1,9,0,0,0);
    assert.equal(h.status(0xff05).length,reject?1:3);
    assert.equal(h.data().length,0);
    assert.ok(h.logs.includes('[g3hs] failed_LinkConnected'));
    assert.ok(!h.logs.includes('[g3hs] linked'));
  }
});

test('late ACK, timer and discovery cannot reset or reopen a later attempt',()=>{
  const h=handshake(); h.link();
  h.run('handleWireFromDs({sender:100,seq:2,type:1,recipient:0,length:2,words:[RS_ADV_MAGIC,2]})');
  assert.equal(h.run('dsPhase'),'established');
  h.status(0xff05)[0].ack(null,true);
  h.wire(5);h.adv();h.timer(80);
  assert.equal(h.run('celioLinkAcked'),false);
  assert.equal(h.status(0xff03).length,2);
  h.start();h.wire(3);h.wire(4,0x5253474f);
  h.status(0xff05)[1].ack(Error('timeout'));
  h.callbacks.partyNotReady({},()=>{});h.timer(200);
  assert.equal(h.status(0xff05).length,2);
  assert.ok(!h.logs.includes('[g3hs] linked'));
});

test('0x5fff both sides close, new handshake and a second successful link',()=>{
  const h=handshake();h.link();
  h.status(0xff05)[0].ack(null,true);h.timer(80);
  h.wire(4,1,0x5fff,0,0,0);
  h.data()[0].ack(null,true);
  h.callbacks.deviceData([{sequence:0,data:[1,255,95,...Array(48).fill(0)]}]);
  assert.equal(h.status(0xff06).length,1);
  h.wire(5);h.adv();
  h.status(0xff06)[0].ack(null,true);
  assert.equal(h.status(0xff03).length,2);
  h.start(); h.wire(3); h.wire(4,0x5253474f);
  h.status(0xff05)[1].ack(null,true); h.timer(80);
  assert.equal(h.logs.filter(l=>l==='[g3hs] linked').length,2);
});

test("a new discovery after losing Leave reopens the prompt, stale Joined does not",()=>{
  const h=handshake();
  h.adv();h.start();h.wire(3);h.adv();
  assert.deepEqual(h.udp,[2,2]);
  h.run("handleWireFromDs({type:3,seq:2,sender:100,recipient:1,length:0,words:[]})");
  assert.equal(h.run('dsPhase'),'discovered');
  h.wire(3);
  assert.equal(h.logs.filter(l=>l==='[g3hs] confirm').length,2);
});

function battle(){
  const h=handshake();
  h.run("celioSessionId='TEST'");
  h.link();h.status(0xff05)[0].ack(null,true);h.timer(80);
  let round=0;
  h.command=word=>h.wire(4,++round,word,0,0,0);
  return h;
}

test("a missing middle batch is replayed with identical contents, in order, once",()=>{
  for(const ackLost of [true,false]){
    const h=battle(), pending=new Map(), output=[];
    let expected=0;
    function receive(item){
      const p=item.body[0];
      if(p.sequence>=expected)pending.set(p.sequence,p.data[1]);
      while(pending.has(expected)){output.push(pending.get(expected));pending.delete(expected++);}
    }
    for(const w of [101,102,103,104])h.command(w);
    h.data().forEach((d,i)=>{
      if(i!==1||ackLost)receive(d);
      d.ack(i===1?Error("timeout"):null,true);
    });
    assert.equal(output.length,ackLost?4:1);
    h.timer(100);
    assert.deepEqual(h.data()[1].body,h.data()[4].body);
    receive(h.data()[4]);h.data()[4].ack(null,true);
    assert.deepEqual(output,[101,102,103,104]);
    assert.equal(h.run("dataWindow.size"),0);
  }
});

test("websocket resume sends only unresolved sequences then drains offline commands",()=>{
  const h=battle();h.command(123);h.command(124);
  h.data()[1].ack(null,true);
  h.callbacks.disconnect();
  h.data()[0].ack(Error("disconnect"));
  h.command(125);assert.equal(h.data().length,2);
  h.callbacks.connect();
  assert.deepEqual(h.data().map(d=>d.body[0].sequence),[0,1,0,2]);
  h.data()[0].ack(null,true);
  assert.equal(h.run("dataWindow.size"),3);
  h.data()[2].ack(null,true);h.data()[3].ack(null,true);
  assert.equal(h.run("dataWindow.size"),0);
});

test("a 64-batch gap bounds later transmissions, ordered ACK releases queued blocks",()=>{
  const h=battle();
  for(let i=1;i<=70;i++)h.command(i);
  assert.equal(h.data().length,64);
  for(const d of h.data().slice(1))d.ack(null,true);
  assert.equal(h.data().length,64);
  h.data()[0].ack(null,true);
  assert.equal(h.data().length,66);
  assert.deepEqual(h.data().slice(64).flatMap(d=>[1,18,35].map(i=>d.body[0].data[i])),[65,66,67,68,69,70]);
});

test("close and new handshake wait for all preceding data, including a missing batch",()=>{
  const h=battle();h.command(99);h.command(0x5fff);
  h.data()[1].ack(null,true);
  h.callbacks.deviceData([{sequence:0,data:[1,255,95,...Array(48).fill(0)]}]);
  assert.equal(h.status(0xff06).length,0);
  h.data()[0].ack(Error("timeout"));h.timer(100);
  h.data()[2].ack(null,true);
  assert.equal(h.status(0xff06).length,1);
});

test("exhausted retries, explicit rejection, offline expiry and queue overflow do not skip a gap",()=>{
  for(const reason of ["exhausted","rejected","resume_timeout","queue_full"]){
    const h=battle();h.command(111);
    if(reason==="rejected")h.data()[0].ack(null,false);
    if(reason==="exhausted"){
      for(let i=0;i<6;i++){
        h.data()[i].ack(Error("timeout"));
        if(i<5)h.timer(100*(i+1));
      }
      assert.equal(h.data().length,6);
    }
    if(reason==="resume_timeout"){h.callbacks.disconnect();h.timer(5000);h.callbacks.connect();}
    if(reason==="queue_full"){h.callbacks.disconnect();for(let i=0;i<385;i++)h.command(77);}
    const count=h.data().length;
    h.command(112);
    assert.equal(count,h.data().length);
    assert.ok(h.logs.some(line=>line.startsWith('[g3data] event='+reason+' ')));
    assert.ok(h.logs.includes('[g3hs] data_failed'));
    assert.equal(h.run("celioTxPending.length+dataWindow.size"),0);
  }
});

test("peer departure cancels retries, future packets and late callbacks cannot enter a new session",()=>{
  const h=battle();h.command(123);h.data()[0].ack(Error('timeout'));
  h.callbacks.partyNotReady({},()=>{});
  h.data()[0].ack(null,true);h.callbacks.connect();
  assert.equal(h.data().length,1);
  assert.equal(h.run("dataWindow.size"),0);
  assert.ok(h.logs.includes('[g3hs] data_failed'));
});

test("incoming gap diagnostics do not skip missing sequences or deliver duplicates",()=>{
  const h=battle();
  const p=n=>({sequence:n,data:[1,n+1,...Array(49).fill(0)]});
  h.callbacks.deviceData([p(1),p(1)]);h.timer(1500);
  assert.ok(h.logs.some(l=>l.startsWith('[g3data] event=rx_gap ')));
  assert.equal(h.run('peerCmdQueue.length'),0);
  h.callbacks.deviceData([p(0),p(1)]);
  assert.equal(h.run('peerCmdQueue.map(a=>a[0]).join()'),'1,2');
});
