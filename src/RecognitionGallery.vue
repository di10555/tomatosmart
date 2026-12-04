<script setup>
defineProps({rows:{type:Array,default:()=>[]}});
const emit=defineEmits(['open']);
function when(createdAt) {
  return new Date(createdAt).toLocaleString('zh-CN', {
    month:'2-digit', day:'2-digit', hour:'2-digit', minute:'2-digit',
  });
}
</script>

<template>
  <section class="panel growth-panel">
    <div class="panel-heading">
      <h2>植物生长状态</h2>
      <button @click="emit('open')">进入成熟度管理</button>
    </div>
    <div v-if="rows.length" class="growth-gallery">
      <figure v-for="r in rows.slice(0,3)" :key="r.id" class="growth-figure">
        <img :src="r.annotated" :alt="'识别标注图 · '+when(r.created_at)" loading="lazy" />
        <figcaption><strong>{{ when(r.created_at) }}</strong><span>{{ r.detections.length }} 个识别目标 · {{ r.mode==='demo'?'演示识别':'YOLO 识别' }}</span></figcaption>
      </figure>
    </div>
    <div v-else class="empty small">还没有识别记录。</div>
  </section>
</template>

<style scoped>
.growth-gallery { display: grid; grid-template-columns: repeat(auto-fit,minmax(min(100%,220px),1fr)); gap: 12px; padding: 4px 14px 14px; }
.growth-figure { margin: 0; overflow: hidden; border: 1px solid var(--line); border-radius: 8px; }
.growth-figure img { display: block; width: 100%; aspect-ratio: 4/3; object-fit: contain; background: #10251d; }
.growth-figure figcaption { display: flex; gap: 6px; flex-wrap: wrap; padding: 10px 13px; font-size: 12px; color: #516d63; }
</style>
