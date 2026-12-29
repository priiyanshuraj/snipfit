// SPDX-License-Identifier: Apache-2.0
'use strict';
const {spawnSync}=require('node:child_process');
const fs=require('node:fs'), os=require('node:os'), path=require('node:path'), assert=require('node:assert/strict');
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'snipfit-mcp-'));
try {
  fs.writeFileSync(path.join(dir,'report.json'),JSON.stringify({status:'OVER',targets:[{id:'board',delta:17,symbol_deltas:[{name:'foo',delta:17}]}]}));
  fs.symlinkSync('/etc/passwd',path.join(dir,'symlink.json'));
  const req=[
    {method:'initialize',params:{protocolVersion:'2025-11-25'}},{method:'tools/list'},
    {method:'tools/call',params:{name:'list_reports',arguments:{}}},
    {method:'tools/call',params:{name:'firmware_budget',arguments:{report:'report.json'}}},
    {method:'tools/call',params:{name:'firmware_budget',arguments:{report:'../report.json'}}},
    {method:'tools/call',params:{name:'firmware_budget',arguments:{report:'symlink.json'}}}
  ].map((x,id)=>JSON.stringify({jsonrpc:'2.0',id,...x})).join('\n')+'\n';
  const p=spawnSync(process.execPath,[path.join(__dirname,'mcp.cjs'),dir],{input:req,encoding:'utf8',timeout:10000});
  assert.equal(p.status,0);const a=p.stdout.trim().split('\n').map(JSON.parse);
  assert.equal(a[0].result.protocolVersion,'2025-11-25');assert.equal(a[1].result.tools.length,3);
  assert.deepEqual(JSON.parse(a[2].result.content[0].text),['report.json']);
  assert.equal(JSON.parse(a[3].result.content[0].text).targets[0].delta,17);
  assert.equal(a[4].result.isError,true);assert.equal(a[5].result.isError,true);
  console.log('PASS: read-only MCP evidence, path traversal and symlink rejection');
}finally{fs.rmSync(dir,{recursive:true,force:true})}
