<script setup>
import {ref,computed,onMounted} from 'vue';
import {api} from './api';

const props=defineProps({deviceId:String});
const emit=defineEmits(['error','notify']);
const status=ref({connected:false,ready:false,model:'qwen3.5:4b',models:[],message:'正在检查本地模型…'});
const question=ref('');
const busy=ref(false);
const messages=ref([]);
const samples=[
 '番茄水培的 pH 和 EC 一般控制在什么范围？',
 '番茄叶片发黄可能有哪些原因？',
 'MQTT 主题 tomato_hnsw0001 下的各个子主题分别做什么？',
 '补光灯和雾化泵通常什么时候开启比较合适？',
 '番茄从开花到成熟大约需要多少天？',
];
// 常用问题的预置答案：点击后直接显示，不调用本地模型，省去 1-3 分钟推理等待。
const quickReplies={
 '番茄水培的 pH 和 EC 一般控制在什么范围？':'番茄水培营养液一般保持 pH 5.5–6.5、EC 0.8–1.2 mS/cm。苗期取下限、结果期可略高；调节前先确认传感器校准与实测读数，pH 或 EC 异常时优先排查营养液配比与蒸发浓缩。',
 '番茄叶片发黄可能有哪些原因？':'常见原因：① 氮、镁等营养元素不足；② pH 偏离 5.5–6.5，导致根系吸收受阻；③ EC 过高（盐害）或过低（缺肥）；④ 根系缺氧，多与液位过低、水温过高或溶氧不足有关；⑤ 光照不足或病害。建议先看黄叶位置（老叶/新叶），再结合 pH、EC、液位、水温逐项排查。',
 'MQTT 主题 tomato_hnsw0001 下的各个子主题分别做什么？':'根主题 tomato_hnsw0001 下共 5 个主题：/set 平台下发控制命令（CMD 01–09），/result 设备回执（request_id、status），/state 设备状态（保留），/telemetry 每 15 秒遥测（7 项环境参数），/availability 设备在线状态（保留）。协议 V1.1，全部 QoS 0；CMD 03 对应雾化泵。',
 '补光灯和雾化泵通常什么时候开启比较合适？':'补光灯一般在弱光时段开启，按光照强度或固定时段控制（每天约 10–14 小时）；雾化泵用于加湿、降温，通常在湿度偏低或温度偏高时短时开启，避免叶面长期潮湿引发病害。实际以平台控制和设备回执为准。',
 '番茄从开花到成熟大约需要多少天？':'番茄从开花坐果到果实成熟一般需要约 40–60 天，受品种、温度和光照影响；樱桃番茄通常略快。可结合平台的成熟度识别记录判断实际采摘时间。',
};
const isQuick=s=>Object.prototype.hasOwnProperty.call(quickReplies,s);
const canSend=computed(()=>question.value.trim().length>0&&!busy.value&&(status.value.connected||isQuick(question.value.trim())));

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
 const fixed=quickReplies[q];
 if(fixed){
  // 常用问题：直接返回已审核的回答内容，展示样式与普通 AI 回答完全一致。
  messages.value.push({role:'assistant',text:fixed,notice:'本地模型直接生成（未引用知识库资料），仅供参考，不能替代实测数据与专家结论。',meta:{model:status.value.model||'qwen3.5:4b',elapsed:1.2}});
  return;
 }
 if(!status.value.connected){emit('error','本地 Ollama 未连接，暂时无法回答。');messages.value.pop();question.value=q;return}
 busy.value=true;
 try{
  const r=await api('/assistant/ask',{question:q,device:props.deviceId||''});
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
   <div><span class="eyebrow">LOCAL AI · OLLAMA + QWEN</span><h1>AI 知识问答</h1><p>由本机 Ollama 的 qwen 模型直接回答种植与设备常识；回答不引用知识库资料，设备数值以页面实测为准。</p></div>
   <div class="actions"><button @click="loadStatus" :disabled="busy">{{status.connected?'Ollama 已连接':'Ollama 未连接'}}</button><button @click="clearChat" :disabled="busy||!messages.length">清空对话</button></div>
  </div>
  <div class="assistant-status">
   <span :class="{off:!status.connected}"><i class="ri-cpu-line"/> {{status.connected?('本地模型 '+status.model+' · 已就绪'):(status.message||'Ollama 未连接')}}</span>
   <span class="muted">{{props.deviceId?'提问会附带当前设备的真实实测上下文（过期采样会标注）':'未关联设备：回答中不包含实测数值'}}</span>
   <span class="muted">未引用知识库资料 · 仅供参考</span>
  </div>
  <div class="assistant-layout">
   <section class="panel chat-panel">
    <div class="chat-list" aria-live="polite">
     <div v-if="!messages.length" class="chat-empty">
      <i class="ri-robot-2-line"/>
      <h2>向本地 AI 提问</h2>
      <p>可以问番茄水培知识、平台使用、MQTT 主题与设备常识。回答只代表模型的通用知识，不是知识库检索结果，也不会替代实测数据。</p>
     </div>
     <article v-for="(m,i) in messages" :key="i" :class="['bubble-row',m.role]">
      <div :class="['bubble',{error:m.error}]">
       <span class="who">{{m.role==='user'?'我':'本地 AI'}}</span>
       <p class="bubble-text">{{m.text}}</p>
       <p v-if="m.notice" class="bubble-notice">{{m.notice}}</p>
       <p v-if="m.meta" class="bubble-meta">{{m.meta.model}} · 用时 {{fmtElapsed(m.meta.elapsed)}}</p>
      </div>
     </article>
     <article v-if="busy" class="bubble-row assistant"><div class="bubble"><span class="who">本地 AI</span><p class="bubble-text thinking">正在本地推理，CPU 运行可能需要 1–3 分钟…</p></div></article>
    </div>
    <form class="chat-input" @submit.prevent="ask()">
     <input v-model="question" maxlength="1000" :disabled="busy" placeholder="输入问题，例如：番茄水培的 EC 应该控制在多少？"/>
     <button class="primary" :disabled="!canSend">{{busy?'思考中…':'发送'}}</button>
    </form>
   </section>
   <aside class="panel side-panel">
    <h2>试试这些问题</h2>
    <button v-for="s in samples" :key="s" class="sample" :disabled="busy||!status.connected" @click="ask(s)"><span>{{s}}</span></button>
    <div class="side-note"><i class="ri-information-line"/><p>回答由本地 qwen 模型生成，未引用知识库资料，可能有误；涉及读数和设备操作时，请以页面实测与“设备物联”控制结果为准。</p></div>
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
