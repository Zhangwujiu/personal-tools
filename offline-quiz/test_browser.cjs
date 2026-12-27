// 只访问本地构建的练习页。使用独立、断网、无界面的浏览器，不接触现有的浏览器配置。
const {chromium}=require('playwright');
const assert=require('node:assert/strict');
const path=require('node:path');
const {pathToFileURL}=require('node:url');

async function exercise(browser,width){
 const context=await browser.newContext({offline:true,viewport:{width,height:900}});
 const page=await context.newPage();
 page.setDefaultTimeout(4000);
 const url=pathToFileURL(path.join(__dirname,'dist','practice.html')).href;
 const errors=[];
 page.on('pageerror',error=>errors.push(error.message));
 page.on('request',request=>{
  if(request.url()!==url&&!request.url().startsWith('data:'))errors.push(request.url());
 });
 await page.goto(url);
 await page.waitForSelector('#answers input');
 const tabs=page.locator('#tabs button');
 const options=page.locator('.option');
 assert.equal(await tabs.count(),3);
 await page.click('#showHelp');
 await page.click('#help button');
 await page.click('#figure');
 await page.click('#enlarge');
 assert.equal(await page.getAttribute('#enlarge','aria-pressed'),'true');
 await page.keyboard.press('Escape');
 await page.click('#submit');
 assert.equal(await page.textContent('#warning'),'请先选择答案。');
 await options.first().click();
 await page.click('#submit');
 assert.equal(await page.textContent('#wrong'),'1');
 await page.reload();
 await tabs.last().click();
 assert.equal(await page.locator('#map button').count(),1);
 assert.equal(await page.isVisible('#feedback'),false);
 await options.nth(2).click();
 await page.click('#submit');
 await tabs.last().click();
 assert.equal(await page.isVisible('#empty'),true);
 await page.click('#start');
 await page.selectOption('#chapter',{value:'统计'});
 assert.equal(await page.locator('#map button').count(),4);
 await page.fill('#number','9.5 s');
 await page.click('#submit');
 assert.equal(await page.isVisible('#feedback'),false);
 await page.fill('#number','９．５个');
 await page.click('#submit');
 assert.equal(await page.textContent('#right'),'1');
 await page.click('#explanation');
 await page.click('#zoom button[data-close]');
 page.once('dialog',dialog=>dialog.accept());
 await page.click('#reset');
 assert.equal(await page.textContent('#right'),'0');
 await page.selectOption('#chapter',{value:''});
 assert.equal(await page.textContent('#right'),'1');
 await tabs.nth(1).click();
 await page.fill('#number','−1.5 V');
 await page.click('#submit');
 assert.equal(await page.textContent('#right'),'1');
 await page.locator('#map button').nth(3).click();
 await page.fill('#number','3.33');
 await page.click('#submit');
 assert.equal(await page.textContent('#right'),'2');

 // 每道示例题先试一次错误答案，再订正，检查判分、题图、解析和分组小结。
 const result=await page.evaluate(async()=>{
  let count=0;
  const failures=[];
  for(let d=0;d<decks.length;++d){
   openMode(String(d));
   for(let i=0;i<group.length;i++){
    go(i);
    const q=group[i];
    if(!el('retry').hidden)el('retry').click();
    if(q.figure)await el('figure').querySelector('img').decode();
    if(q.options){
     const inputs=[...el('answers').querySelectorAll('input')];
     (inputs.find(x=>!q.answer.includes(x.value))||inputs[0]).click();
    }else el('number').value='-999999';
    el('submit').click();
    if(el('feedback').hidden||!el('feedback').classList.contains('miss'))failures.push(q.id+' error');
    el('retry').click();
    if(!q.options)el('number').value=String(q.answer)+q.unit;
    else for(const a of q.answer)el('answers').querySelector('input[value="'+a+'"]').click();
    el('submit').click();
    if(q.solution)await el('explanation').querySelector('img').decode();
    if(el('feedback').hidden||el('feedback').classList.contains('miss'))failures.push(q.id+' correct');
    if(document.documentElement.scrollWidth>innerWidth+1)failures.push(q.id+' width');
    count++;
   }
   if(Number(el('right').textContent)!==group.length)failures.push('count');
   el('next').click();
   if(el('summary').hidden)failures.push('summary');
  }
  return {count,failures};
 });
 assert.equal(result.count,12);
 assert.deepEqual(result.failures,[]);
 assert.deepEqual(errors,[]);
 console.log(width+'px, '+result.count+' questions, offline PASS');
 await context.close();
}

(async()=>{
 const browser=await chromium.launch({channel:process.env.QUIZ_BROWSER||undefined,headless:true});
 try{
  for(const width of [1280,390,320])await exercise(browser,width);
 }finally{
  await browser.close();
 }
})().catch(error=>{console.error(error);process.exitCode=1});
