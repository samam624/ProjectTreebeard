// How alike the recorded MSV4 watering cycles of one pot are: early drying speed, days to WATER NOW, the
// drying speed at fixed days, and soil capacitance before / 36 h after each watering. Offline, reads the
// slope fixtures only. Why: MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md
// Run from the repo root: node cloud/research/msv4_cycle_repeatability.mjs   (hours printed are UTC)
import {readFileSync} from "node:fs"; import {pathToFileURL,fileURLToPath} from "node:url"; import {dirname,join} from "node:path";
const d=join(dirname(fileURLToPath(import.meta.url)),"..","supabase","functions","receiver-snapshot");
const {runBalance,autoAirCd,med}=await import(pathToFileURL(d+"/water-balance.ts"));
const {slopeHourly}=await import(pathToFileURL(d+"/slope.ts"));
for(const s of ["10","11","14"]){
 const fx=JSON.parse(readFileSync(`${d}/fixtures/slope-sensor${s}.json`));const src=JSON.parse(readFileSync(`${d}/fixtures/${fx.rowsFrom}`));
 const run=runBalance(src.rows,src.cdAir??autoAirCd(src.rows)); const sl=slopeHourly(run); const n=sl.state.length;
 const W=(e)=>{const v=[];for(let j=Math.max(0,e-24);j<e;j++)if(run.ctx[j]==="soil"&&run.cs[j]!==null)v.push(run.cs[j]);return v.length>=8?med(v):null};
 const rate=i=>{const a=W(i),b=W(i-48);return a===null||b===null?null:(b-a)/2};
 const st=[...new Set(sl.cycle.filter(c=>c!==null))];
 console.log("sensor",s,"hours",n,"segments",run.segments.map(x=>x.start).join());
 st.forEach((c,k)=>{let e=c;while(e+1<n&&sl.cycle[e+1]===c)e++;
  let r0=null,f=null;for(let i=c+84;i<=e;i++){const r=rate(i);if(r0===null&&r>0)r0=r;if(f===null&&sl.state[i]==="water now")f=i}
  const at=h=>c+h<=e?rate(c+h)?.toFixed(3):"-";
  const csA=W(Math.min(c+36,e)), pre=W(c);
  console.log(` start ${new Date((run.first+c)*36e5).toISOString().slice(0,13)} len ${((e-c+1)/24).toFixed(1)}d r0 ${r0?.toFixed(3)} fire ${f===null?"-":((f-c)/24).toFixed(1)+"d"} endratio ${sl.ratio[e]?.toFixed(2)} rates d3.5/5/6/7/9/11 ${[84,120,144,168,216,264].map(at).join(" ")} C before ${pre?.toFixed(1)} after ${csA?.toFixed(1)}`)});
}
