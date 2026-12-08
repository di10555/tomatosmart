<script setup>
import {ref,computed,onMounted} from 'vue';
import {api} from './api';

const props=defineProps({deviceId:String,rack:Boolean});
const emit=defineEmits(['error','notify']);
const status=ref({connected:false,ready:false,model:'qwen3.5:4b',models:[],message:'正在检查本地模型…'});
const question=ref('');
const busy=ref(false);
const messages=ref([]);
const rackReplies={
 '鱼菜架的水从哪里回流？':'下层提升泵把水送到种植箱，再由上层回流泵送回鱼缸。双泵轮流工作。接通负载前，要先验证独立重力溢流能接住提升泵流量。',
 '为什么 pH 显示模拟值？':'比赛版暂时显示固定的 pH 6.80。它只用于演示，水质判断需要更换、标定传感器后取得实测值。',
 '怎么用 P4 抓拍做番茄识别？':'P4 约每 10 秒回传一张照片。进入「影像识别」，看到 P4 摄像头的画面后，设置置信度并点击「识别这张照片」。结果和标注图会保存到台架识别记录。',
 '继电器吸合了，泵为什么不转？':'先在「设备控制」点「全部停泵」。三只泵的额定供电为 5 V DC。检查泵电源与继电器 COM、NO 的接线，并核对泵启动时两端的电压。',
 '为什么两支水温探头没有分层显示？':'两支 DS18B20 共用同一条总线，需要在 P4 固件按 ROM 编号绑定上下层。「环境监测」会先显示未绑定的探头读数。',
};
const samples=computed(()=>props.rack?Object.keys(rackReplies):['番茄叶片发黄可能有哪些原因？','怎么查看 MQTT 遥测和回执？','番茄从开花到成熟大约需要多少天？']);
const quickReplies=computed(()=>props.rack?rackReplies:{});
const isQuick=s=>Object.prototype.hasOwnProperty.call(quickReplies.value,s);
const canSend=computed(()=>question.value.trim().length>0&&!busy.value&&(status.value.ready||isQuick(question.value.trim())));

async function loadStatus(){
 emit('error','');
 try{status.value=await api('/assistant/status')}
 catch(e){status.value={connected:false,ready:false,model:'qwen3.5:4b',models:[],message:e.message};emit('error',e.message)}
}
async function ask(text){
 if(busy.value)return;
 const q=(typeof text==='string'?text:question.value).trim();
 if(!q)return;
 question.value='';emit('error','');
 messages.value.push({role:'user',text:q});
 const fixed=isQuick(q)?quickReplies.value[q]:null;
 if(fixed){
  messages.value.push({role:'assistant',text:fixed,notice:'来源 · 台架接线与部署说明',fixed:true});
  return;
 }
 if(!status.value.ready){emit('error',status.value.message||'本地模型尚未就绪。');messages.value.pop();question.value=q;return}
 busy.value=true;
 try{
  const r=await api('/assistant/ask',{question:q,scope:props.rack?'aquaponics':'device',device:props.rack?'':(props.deviceId||'')});
  messages.value.push({role:'assistant',text:r.answer,notice:r.notice,meta:{model:r.model,elapsed:r.elapsed_seconds}});
 }catch(e){
  messages.value.push({role:'assistant',text:'回答失败：'+e.message,error:true});
  emit('error',e.message);
 }finally{busy.value=false}
}
function clearChat(){if(!busy.value)messages.value=[]}
function fmtElapsed(seconds){if(typeof seconds!=='number')return '—';return seconds<=0?'即时':Math.max(1,Math.round(seconds))+' 秒'}
onMounted(loadStatus);
</script>

<template>
 <div class="assistant-page">
  <div class="page-heading">
   <div><span v-if="!props.rack" class="eyebrow">LOCAL AI · OLLAMA + QWEN</span><h1>{{ props.rack ? '知识问答' : 'AI 知识问答' }}</h1><p>{{ props.rack ? '查询鱼菜共养与台架使用方法，也可向本地 Ollama 模型提问。' : '由本机 Ollama 的 qwen 模型直接回答种植与设备常识；回答不引用知识库资料，设备数值以页面实测为准。' }}</p></div>
   <div class="actions"><button @click="loadStatus" :disabled="busy">{{props.rack?'检查模型连接':status.connected?'Ollama 已连接':'Ollama 未连接'}}</button><button @click="clearChat" :disabled="busy||!messages.length">清空对话</button></div>
  </div>
  <div class="assistant-status">
   <span :class="{off:!status.connected}"><i class="ri-cpu-line"/> {{status.ready?('本地模型 '+status.model+' · 已就绪'):(status.message||'Ollama 未连接')}}</span>
   <span class="muted">{{props.rack?'鱼菜架 · 仅使用当前有效的实测数据':props.deviceId?'当前番茄架 · 仅使用当前有效的实测数据':'未关联设备'}}</span>
   <span v-if="!props.rack" class="muted">未引用知识库资料 · 仅供参考</span>
  </div>
  <div class="assistant-layout">
   <section class="panel chat-panel">
    <div class="chat-list" aria-live="polite">
     <div v-if="!messages.length" class="chat-empty">
      <i class="ri-robot-2-line"/>
      <h2>向本地 AI 提问</h2>
      <p>{{props.rack?'可从右侧选一个台架常见问题，或输入你想了解的内容。':'可以问鱼菜共养、番茄水培或平台使用问题。带来源的资料检索在课程资源页。'}}</p>
     </div>
     <article v-for="(m,i) in messages" :key="i" :class="['bubble-row',m.role]">
      <div :class="['bubble',{error:m.error}]">
       <span class="who">{{m.role==='user'?'我':m.fixed?'项目说明':'本地 AI'}}</span>
       <p class="bubble-text">{{m.text}}</p>
       <p v-if="m.notice" class="bubble-notice">{{m.notice}}</p>
       <p v-if="m.meta" class="bubble-meta">{{m.meta.model}} · 用时 {{fmtElapsed(m.meta.elapsed)}}</p>
      </div>
     </article>
     <article v-if="busy" class="bubble-row assistant"><div class="bubble"><span class="who">本地 AI</span><p class="bubble-text thinking">正在本地推理，CPU 运行可能需要 1–3 分钟…</p></div></article>
    </div>
    <form class="chat-input" @submit.prevent="ask()">
     <input v-model="question" maxlength="1000" :disabled="busy" aria-label="输入种植或设备问题" placeholder="输入种植或设备问题"/>
     <button class="primary" :disabled="!canSend">{{busy?'思考中…':'发送'}}</button>
    </form>
   </section>
   <aside class="panel side-panel">
    <h2>试试这些问题</h2>
    <button v-for="s in samples" :key="s" class="sample" :disabled="busy||(!status.ready&&!isQuick(s))" @click="ask(s)"><span>{{s}}</span></button>
    <div class="side-note"><i class="ri-information-line"/><p>{{props.rack?'常见问题整理自项目说明。核对实时读数和泵的输出时，请查看「环境监测」与「设备控制」。':'回答由本地 qwen 模型生成，未引用知识库资料，可能有误；涉及读数和设备操作时，请以页面实测与“设备物联”控制结果为准。'}}</p></div>
   </aside>
  </div>
 </div>
</template>

<style scoped>
.assistant-page{display:grid;gap:18px}
.assistant-status{display:flex;flex-wrap:wrap;align-items:center;gap:10px 22px;font-size:12px;color:var(--green);padding:10px 0;border-bottom:1px solid var(--line)}
.assistant-status .off{color:#9a6727}
.assistant-status .muted{color:#687972}
.assistant-layout{display:grid;grid-template-columns:minmax(0,1fr) 280px;gap:18px;align-items:start}
.assistant-layout>*{min-width:0}
.chat-panel{display:flex;flex-direction:column;min-height:520px}
.chat-list{flex:1;display:flex;flex-direction:column;gap:14px;padding:4px 2px 18px;min-height:420px;max-height:calc(100vh - 360px);overflow:auto}
.chat-empty{display:flex;flex-direction:column;align-items:center;justify-content:center;text-align:center;gap:8px;color:#687972;padding:48px 20px;flex:1}
.chat-empty i{font-size:38px;color:#8cc7a8}
.chat-empty h2{font-size:18px;color:#1d3529;margin:0}
.chat-empty p{max-width:460px;font-size:13px;line-height:1.9;margin:0}
.bubble-row{display:flex}
.bubble-row.user{justify-content:flex-end}
.bubble{max-width:88%;display:grid;gap:6px;padding:12px 14px;border-radius:10px;background:#f3f7f4;border:1px solid #e2e6e2}
.bubble-row.user .bubble{background:#e7f3ec;border-color:#cfe4d8}
.bubble.error{background:#fdf1ef;border-color:#f2d2cc}
.who{font-size:11px;letter-spacing:.5px;color:#559079;font-weight:600}
.bubble-text{margin:0;white-space:pre-wrap;overflow-wrap:anywhere;font-size:14px;line-height:1.9;color:#243b30}
.bubble-notice,.bubble-meta{margin:0;font-size:11px;color:#82948c}
.bubble-notice{border-top:1px dashed #d5e2da;padding-top:6px}
.thinking{color:#687972}
.chat-input{display:flex;gap:10px;padding-top:14px;border-top:1px solid var(--line)}
.chat-input input{flex:1;min-width:0}
.side-panel{display:grid;gap:10px;min-width:0}
.side-panel h2{font-size:14px;margin:0 0 4px;color:#243b30}
.sample{display:flex;align-items:flex-start;justify-content:space-between;gap:8px;text-align:left;font-size:12px;line-height:1.7;padding:9px 11px;border:1px solid var(--line);border-radius:6px;background:#fffefa;color:#315848;cursor:pointer;white-space:normal;overflow-wrap:anywhere}
.sample:hover:not(:disabled){border-color:#8cc7a8;background:#f3f9f5}
.sample:disabled{opacity:.55;cursor:not-allowed}
.side-note{display:flex;gap:8px;margin-top:6px;padding:10px;border-top:1px solid var(--line);color:#687972;font-size:11px;line-height:1.8}
.side-note i{color:#9a6727;font-size:14px;margin-top:1px}
.side-note p{margin:0}
@media(max-width:900px){.assistant-layout{grid-template-columns:1fr}.chat-list{max-height:60vh}.side-panel{order:2}}
</style>
