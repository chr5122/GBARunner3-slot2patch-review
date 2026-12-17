// A minimal, entirely local Engine.IO/Socket.IO peer and a UDP DS simulator.
// Run with the installed bridge path, or npm ci in celio-bridge first.
const assert = require('node:assert/strict');
const { spawn } = require('node:child_process');
const { once } = require('node:events');
const dgram = require('node:dgram');
const path = require('node:path');
const { createRequire } = require('node:module');
const { setTimeout: sleep } = require('node:timers/promises');
const { test } = require('node:test');
const script = path.resolve(process.argv[2] || path.join(__dirname,'../celio_udp_bridge.mjs'));
const { WebSocketServer } = createRequire(script)('ws');
const host = '127.0.0.1';
async function waitFor(check, reason) {
  for(let n=0;n<300;n++) {
    if (check()) return;
    await sleep(10);
  }
  throw Error(reason);
}
for (const fault of ['none','status','data','socket']) test("real Node bridge: handshake, data, UDP retry, Leave; fault="+fault, async t=>{
  const lostAck=fault==='status';
  const udp = dgram.createSocket('udp4');
  udp.bind(0,host);
  await once(udp,'listening');
  const ws = new WebSocketServer({port:0,host});
  await once(ws,'listening');
  const child = spawn(process.execPath,[script,'--relay',host+':'+udp.address().port,
    '--room','11','--celio-url','ws://'+host+':'+ws.address().port],{stdio:['ignore','pipe','pipe']});
  let logs = '';
  for(const stream of [child.stdout,child.stderr]) stream.on('data',chunk=>logs+=chunk);
  t.after(()=>{
    if(child.exitCode===null) child.kill('SIGKILL');
    for(const client of ws.clients)client.terminate();
    ws.close();udp.close();
  });
  let addr,cid,seq=0;
  const frames=[],events=[],batches=[],connected=[];
  const attempts=[];
  let release;
  udp.on('message',(buf,rinfo)=>{
    addr=rinfo;
    cid=buf.readUInt16LE(8);
    if(buf[3]===3) frames.push(buf);
  });
  const send=(type,target,...words)=>{
    const buf=Buffer.alloc(36+4*words.length);
    buf.write('G3'); buf[2]=1;buf[3]=3;buf.writeUInt32LE(11,4);
    buf.writeUInt16LE(cid===3?5:3,8);buf.writeUInt16LE(++seq,10);
    [0x31524647,seq,type,100,target,words.length,...words].forEach((v,i)=>buf.writeUInt32LE(v,12+4*i));
    udp.send(buf,addr.port,host);
  };
  ws.on('connection',c=>{
    c.send('0'+JSON.stringify({sid:'local',upgrades:[],pingInterval:25000,pingTimeout:20000,maxPayload:100000}));
    c.on('message',raw=>{
      const msg=raw.toString();
      if(msg.startsWith("40")) return c.send('40{"sid":"local"}');
      const m=msg.match(/^42(\d+)(\[.*\])$/);
      if(!m)return;
      const [event,body]=JSON.parse(m[2]);
      const ack=value=>c.send('43'+m[1]+JSON.stringify([value]));
      const emit=(event,body)=>c.send("42"+JSON.stringify([event,body]));
      if(event==='sessionCreate') {
        ack({variant:"Ok",value:{id:"TEST"}});
        emit('partyReady',{uuid:"party"});
      } else if(event==='deviceStatus'){
        events.push(body.linkStatus);
        if(body.linkStatus===0xff05){
          connected.push(body.uuid);
          if(lostAck && connected.length===1)return;
        }
        ack(true);
        if(body.linkStatus===0xff02) emit('deviceCommand',{command:16,uuid:'seat',args:{playerIndex:0,playerCount:2}});
        if(body.linkStatus===0xff03) release=()=>emit('deviceCommand',{command:18,uuid:'start'});
      } else if(event==='deviceData') {
        attempts.push(body);
        if(attempts.length===1 && fault==='socket')return c.terminate();
        if(attempts.length===1 && fault==='data')return;
        batches.push(...body);ack(true);
      }
    });
  });
  await waitFor(()=>addr && logs.includes("PlayerSettings:"),"bridge did not initialize");
  send(1,0,0x52534c4b,2);
  await waitFor(()=>release,"no HandshakeReceived");
  await sleep(200);
  assert.equal(frames.length,0,"early Join");
  release();
  await waitFor(()=>frames.length && logs.includes("StartHandshake (0x12)"),"no Join");
  assert.equal(frames[0].readUInt32LE(20),2);
  send(3,1);send(4,1,0x5253474f);
  await waitFor(()=>events.includes(0xff05),"no LinkConnected");
  assert.match(logs,/\[g3hs\] confirm/);
  send(4,1,1,7,0,0,0);
  await waitFor(()=>batches.length && frames.length>=2,"no data");
  await sleep(40);
  assert.equal(connected.length,lostAck?2:1);
  if(fault==='socket'||fault==='data'){
    assert.equal(attempts.length,2);
    assert.deepEqual(attempts[0],attempts[1]);
    assert.match(logs,/\[g3data\] event=recovered /);
    if(fault==='socket')assert.match(logs,/event=ws_down [^\n]*[\s\S]*event=ws_up /);
  }
  assert.equal(new Set(connected).size,1);
  assert.match(logs,/\[g3hs\] linked/);
  assert.equal(frames.length,2);
  assert.equal(batches[0].data[1],7);
  assert.equal(frames[1].readUInt32LE(36),1);
  send(4,1,1,7,0,0,0);
  await waitFor(()=>frames.length>=3,"no retransmit reply");
  assert.equal(frames[2].readUInt32LE(36),0x80000001);
  const exited=once(child,'exit');
  child.kill("SIGTERM");
  assert.deepEqual(await exited,[0,null]);
  await waitFor(()=>frames.length>=4,"missing final Leave");
  assert.equal(frames[3].readUInt32LE(20),5);
  assert.equal(batches.length,1);
});
