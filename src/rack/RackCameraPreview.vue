<script setup>
import { computed, ref, watch } from 'vue';
import { cameraStates, dateTime } from './rack-model';

const props = defineProps({ camera: Object, cameraError: String, sample: Object });
const failed = ref(false);
watch(() => props.camera?.image, () => { failed.value = false; });
const state = computed(() => {
  if (props.cameraError) return '摄像头服务连接异常';
  if (failed.value) return '照片已更新，正在等下一次同步';
  if (props.camera?.image) return '最新抓拍';
  const diagnosis = cameraStates[props.sample?.cameraState];
  if (diagnosis) return diagnosis;
  if (props.camera?.has_photo && props.camera.stale) return '最近一张照片已超过 30 秒';
  return props.camera ? '等待 ESP32-P4 上传照片' : '正在读取摄像头状态';
});
</script>

<template>
  <figure class="rack-camera-preview">
    <div class="camera-viewport">
      <img v-if="camera?.image && !failed" :key="camera.image" :src="camera.image" alt="ESP32-P4 实时上传的种植区抓拍" @error="failed = true" />
      <div v-else class="camera-placeholder"><span><i class="ri-video-line" aria-hidden="true" /></span><p>{{ state }}</p></div>
    </div>
    <figcaption><span><b :class="{ online: camera?.image && !failed }" />{{ camera?.image && !failed ? state : 'P4 USB 摄像头' }}</span><time v-if="camera?.received_at" :datetime="camera.received_at">收到 {{ dateTime(camera.received_at) }}</time></figcaption>
  </figure>
</template>
