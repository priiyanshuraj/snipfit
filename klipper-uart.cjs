// SPDX-License-Identifier: Apache-2.0
// ATmega2560 boot UART model. The AVR executes the program and its UDRE ISR.
// The peripheral only exposes readiness and records writes to UDR0.
const fs = require('node:fs');
const {CPU, avrInstruction} = require('avr8js');
const rom = new Uint16Array(128*1024);
const image = fs.readFileSync(process.argv[2]);
if (!image.length || image.length > rom.byteLength) throw Error('invalid ROM');
new Uint8Array(rom.buffer).set(image);
const cpu = new CPU(rom, 0x2100);
const tx = [];
const empty = {address:0x34, flagRegister:0xc0, flagMask:32,
               enableRegister:0xc1, enableMask:32, constant:false};
let ready=0, last=0, irqs=0, entered=0;
cpu.writeHooks[0xc6] = value => {
  if (!(cpu.data[0xc1] & 8)) throw Error('UART disabled');
  tx.push(value);
  cpu.data[0xc0] &= ~0x60;
  ready = cpu.cycles + 10 * (cpu.data[0xc0]&2 ? 8 : 16) * (1+cpu.data[0xc4]+256*cpu.data[0xc5]);
  cpu.clearInterrupt(empty);
  last=cpu.cycles;
  return true;
};
cpu.readHooks[0x84] = () => (cpu.cycles>>3)&255;
cpu.readHooks[0x85] = () => (cpu.cycles>>11)&255;
while (cpu.cycles < 2000000 && tx.length < 64) {
  if (cpu.cycles>=ready) {
    cpu.data[0xc0] |= 0x20;
    if ((cpu.data[0xc1]&32) && (cpu.data[0x5f]&128)) {
      cpu.queueInterrupt(empty);
      ++irqs;
    }
  }
  if(cpu.pc===0x34)++entered;
  if(entered===1 && irqs===1 && process.env.TRACE_ISR)console.error('ISR',cpu.pc,rom[cpu.pc].toString(16));
  avrInstruction(cpu);
  cpu.tick();
  if (tx.length && cpu.cycles-last>32000) break;
}
console.error('irqs',irqs,entered,'SP',cpu.SP,'UCSR',cpu.data[0xc1],'sreg',cpu.data[0x5f]);
console.error('UART0 writes',Buffer.from(tx).toString('hex'),'cycles',cpu.cycles,'pc',cpu.pc);
if(tx.length!==6 || tx[0]!==6 || (tx[1]&0xf0)!==0x10 || tx[5]!==0x7e)throw Error('invalid startup frame');
let crc=0xffff;
for(const b of tx.slice(0,-3)){
  crc^=b;
  for(let j=0;j<8;++j)crc=(crc&1)?(crc>>>1)^0x8408:crc>>>1;
}
if(tx[3]!==crc>>>8 || tx[4]!== (crc&255))throw Error('CRC mismatch');
process.stdout.write(Buffer.from(tx));
