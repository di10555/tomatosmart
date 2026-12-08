<script setup>
import { computed, onBeforeUnmount, onMounted, ref } from 'vue';
import { api } from '../api';
import RecognitionImage from '../RecognitionImage.vue';
import RackCameraPreview from './RackCameraPreview.vue';
import { dateTime, rackId } from './rack-model';

const props = defineProps({ sample: Object, camera: Object, cameraError: String, model: Object, canEdit: Boolean });
const emit = defineEmits(['refresh', 'notice', 'modelRefresh']);
const lifetime = new AbortController();
const matures = ['未成熟', '半成熟', '成熟'];
const confidence = ref(65);
const file = ref(null);
const pinned = ref(null);
const rows = ref([]);
const active = ref(null);
const busy = ref('');
const error = ref('');
const archiveError = ref('');
const loading = ref(true);
const maturity = ref('all');
const minVisible = ref(65);
const savedMinimum = computed(() => Math.round((active.value?.model?.confidence_threshold ?? 0.65) * 100));
const visible = computed(() => (active.value?.detections || []).filter(item => item.confidence * 100 + 1e-6 >= minVisible.value && (maturity.value === 'all' || item.label === maturity.value)));
const distribution = computed(() => matures.map(label => ({ label, count: visible.value.filter(item => item.label === label).length })));
const modelState = computed(() => props.model?.error || (props.model?.ready ? 'YOLO 已就绪' : props.model?.configured ? 'YOLO 已配置，首次识别时加载' : '后端尚未配置 YOLO 权重'));

function choose(record) {
  active.value = record;
  minVisible.value = savedMinimum.value;
  maturity.value = 'all';
}

async function loadArchive() {
  loading.value = true;
  try {
    rows.value = (await api(`/recognitions?device=${rackId}`, undefined, 'GET', { signal: lifetime.signal }))
      .filter(row => row.device === rackId && row.mode === 'yolo');
    archiveError.value = '';
  } catch (e) {
    if (!lifetime.signal.aborted) archiveError.value = e.message;
  } finally { loading.value = false; }
}

function changeFile(event) {
  file.value = event.target.files?.[0] || null;
  error.value = '';
}

async function identify(source) {
  if (busy.value || !props.canEdit) return;
  if (!props.model?.configured) return;
  busy.value = source;
  error.value = '';
  const threshold = Number(confidence.value) / 100;
  try {
    if (source === 'camera') {
      pinned.value = await api('/aquaponics/camera/retain', { sha: props.camera.sha256 }, 'POST', { signal: lifetime.signal });
    } else if (source === 'upload') {
      const body = new FormData();
      body.append('file', file.value);
      pinned.value = await api('/aquaponics/photos', body, 'POST', { signal: lifetime.signal });
    }
    const record = await api('/recognitions', { photo_id: pinned.value.id, confidence_threshold: threshold }, 'POST', { signal: lifetime.signal });
    choose(record);
    rows.value = [record, ...rows.value.filter(row => row.id !== record.id)];
    pinned.value = null;
    emit('notice', '识别结果已保存。');
  } catch (e) {
    if (!lifetime.signal.aborted) error.value = e.message;
    if (e.status === 409 && source === 'camera') emit('refresh');
  } finally { busy.value = ''; emit('modelRefresh'); }
}

onMounted(loadArchive);
onBeforeUnmount(() => lifetime.abort());
</script>

<template>
  <div class="rack-page">
    <div class="page-heading"><div><h1>影像识别</h1><p>查看上层种植区抓拍，识别番茄果实并记录成熟度。</p></div><span class="tag model-status" :class="model?.ready ? 'water' : model?.error || !model?.configured ? 'amber' : ''"><i class="ri-cpu-line" aria-hidden="true" /> {{ modelState }}</span></div>
    <div class="imaging-layout">
      <section class="surface panel-pad imaging-source">
        <div class="surface-heading"><div><h2>P4 摄像头</h2><p>主板正常时约每 10 秒推送一张照片。</p></div><button class="button" @click="$emit('refresh')"><i class="ri-refresh-line" aria-hidden="true" />刷新画面</button></div>
        <RackCameraPreview :sample="sample" :camera="camera" :camera-error="cameraError" />
        <form v-if="canEdit" class="image-form" @submit.prevent="identify('upload')">
          <div><label for="rack-confidence">推理最低置信度 <strong>{{ confidence }}%</strong></label><input id="rack-confidence" v-model.number="confidence" type="range" min="10" max="95" :disabled="Boolean(busy)" /></div>
          <button class="button primary" type="button" :disabled="!camera?.image || Boolean(busy) || !model?.configured" @click="identify('camera')"><i class="ri-focus-3-line" aria-hidden="true" />{{ busy === 'camera' ? '正在识别' : '识别这张照片' }}</button>
          <div class="file-row"><label for="rack-photo">也可上传种植区照片</label><input id="rack-photo" type="file" accept="image/*" :disabled="Boolean(busy)" @change="changeFile" /><button class="button" :disabled="!file || Boolean(busy) || !model?.configured">{{ busy === 'upload' ? '正在处理' : '上传并识别' }}</button></div>
          <p v-if="error" class="inline-alert" role="alert">{{ error }}</p>
          <button v-if="error && pinned" class="button" type="button" :disabled="Boolean(busy) || !model?.configured" @click="identify('retry')">重试已保存的照片</button>
        </form>
        <p v-else class="metric-note">当前身份可查看抓拍与识别记录。</p>
      </section>
      <section class="surface panel-pad imaging-results">
        <div class="surface-heading"><div><h2>成熟度结果</h2><p v-if="active">{{ dateTime(active.created_at) }} · 推理阈值 {{ savedMinimum }}%</p><p v-else>查看番茄数量、分类和置信度。</p></div></div>
        <template v-if="active">
          <div class="result-summary"><div v-for="item in distribution" :key="item.label"><span>{{ item.label }}</span><strong>{{ item.count }}<small> 个</small></strong></div></div>
          <div class="result-filters"><label>成熟度<select v-model="maturity"><option value="all">全部</option><option v-for="label in matures" :key="label">{{ label }}</option></select></label><label v-if="savedMinimum < 99">筛选置信度 {{ minVisible }}%<input v-model.number="minVisible" type="range" :min="savedMinimum" max="99" /></label></div>
          <div class="annotated-preview"><RecognitionImage :source="active.original" :detections="visible" /></div>
          <p v-if="!visible.length" class="metric-note">当前筛选下没有识别目标。</p>
          <ol v-else class="detection-list"><li v-for="(item, index) in visible" :key="index"><span>{{ index + 1 }}. {{ item.label }}</span><strong>{{ (item.confidence * 100).toFixed(1) }}%</strong></li></ol>
        </template>
        <div v-else class="empty-state"><i class="ri-scan-2-line" aria-hidden="true" /><p>识别新照片，或从下方打开历史结果。</p></div>
      </section>
    </div>
    <section class="surface panel-pad">
      <div class="surface-heading"><div><h2>台架识别记录</h2><p>来自本台架的 YOLO 识别结果。</p></div><button class="button" :disabled="loading" @click="loadArchive">刷新记录</button></div>
      <p v-if="archiveError" class="inline-alert" role="alert">{{ archiveError }}</p>
      <div v-if="rows.length" class="archive-grid">
        <button v-for="record in rows" :key="record.id" type="button" class="archive-card" :aria-pressed="active?.id === record.id" @click="choose(record)"><img :src="record.annotated" alt="" loading="lazy" /><span><strong>{{ dateTime(record.created_at) }}</strong><small>{{ record.summary?.fruit_count ?? record.detections.length }} 个识别目标</small></span></button>
      </div>
      <p v-else-if="!archiveError" class="muted">{{ loading ? '正在读取识别记录。' : '暂无识别记录。' }}</p>
    </section>
  </div>
</template>
