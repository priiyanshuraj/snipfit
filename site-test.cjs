// SPDX-License-Identifier: Apache-2.0
// Run beside index.html with Node 22+, Google Chrome and playwright-core.
const { chromium } = require('playwright-core');
const assert = require('node:assert/strict');
const { pathToFileURL } = require('node:url');
const path = require('node:path');

async function test(browser) {
  const errors = [];
  const page = await browser.newPage({reducedMotion: 'reduce'});
  page.on('pageerror', e => { console.error(e.message); errors.push(e.message); });
  const open = () => page.goto(pathToFileURL(path.resolve(__dirname, 'index.html')).href);
  const visible = async i => {
    await page.waitForFunction(n => parseInt(document.getElementById('page').textContent) === n, i, {timeout: 5000});
    return page.evaluate(() => {
      const box = s => document.querySelector(s).getBoundingClientRect();
      return {
        fits: document.documentElement.scrollWidth <= innerWidth,
        top: box('.copy').top >= box('header').bottom - 1,
        bottom: box('.rail').bottom <= innerHeight + 1,
        readout: box('.readout').bottom <= box('.rail').top + 1,
        model: box('canvas').height >= 130,
        painted: document.querySelector('canvas').getContext('2d')
          .getImageData(0,0,document.querySelector('canvas').width,document.querySelector('canvas').height)
          .data.some((v,i) => i%4===3 && v>0)
      };
    });
  };
  for (const [width,height] of [[320,568],[360,740],[390,844],[768,1024],[1024,640],[1280,720],[1440,900]]) {
    await page.setViewportSize({width,height});
    await open();
    for (let i=1;i<=10;i++) {
      if(i>1) await page.locator('#scroll').click();
      const checks=await visible(i).catch(async e=>{ console.log('blocked',width,i,await page.locator('#page').textContent(),await page.locator('canvas').boundingBox()); throw e; });
      for (const [name,pass] of Object.entries(checks)) if(!pass) { console.log(width+' scene '+i+' '+name); errors.push(width+' scene '+i+' '+name); }
    }
    await page.locator('#scroll').click();
    await page.waitForURL(url => url.hash === '#benchmarks', {timeout:5000});
    assert.deepEqual(await page.locator('.data b').allTextContents(), ['11.33%','5.53%','4.40%','3.91%','3.52%']);
    await page.locator('#enterprise').scrollIntoViewIfNeeded();
    assert.equal(await page.locator('#enterprise iframe').count(),1);
    const fleet=page.frameLocator('#enterprise iframe');
    await fleet.locator('.project').first().waitFor();
    assert.equal(await fleet.locator('.project').count(),2);
    await fleet.locator('#query').fill('fixture-mini');
    assert.equal(await fleet.locator('.project:visible').count(),1);
    await fleet.locator('#query').fill('');
    assert.equal(await fleet.locator('.project:visible').count(),2);
    await page.locator('nav [href="#install"]').click();
    assert.equal(await page.locator('.terminal button').count(),3);
    await page.locator('footer [href="#tour"]').click();
    await visible(1);
    console.log(width+'x'+height+' checked');
  }
  await page.emulateMedia({reducedMotion:'no-preference'});
  await page.mouse.wheel(0,700);
  await visible(2);
  await page.mouse.wheel(0,-700);
  await visible(1);
  await page.setViewportSize({width:844,height:390});
  await page.waitForFunction(()=>document.querySelectorAll('.copy article[hidden]').length===0);
  assert.deepEqual(errors,[]);
}
(async () => {
  const browser = await chromium.launch(process.env.CHROMIUM_PATH ? {executablePath:process.env.CHROMIUM_PATH,args:['--no-sandbox']} : {channel:'chrome'});
  try { await test(browser); } finally { await browser.close(); }
})().catch(e=>{console.error(e);process.exitCode=1});
