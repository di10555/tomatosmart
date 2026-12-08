<script setup>
import { computed, defineAsyncComponent, nextTick, onBeforeUnmount, onMounted, ref } from 'vue';
import { api, setSessionRecovery } from '../api';
import { rackCamera } from '../rack-camera';
import Assistant from '../Assistant.vue';
import RackOverview from './RackOverview.vue';
import RackControls from './RackControls.vue';
import RackImaging from './RackImaging.vue';
import { actions, dateTime, pages, readPage } from './rack-model';

const RackEnvironment = defineAsyncComponent(() => import('./RackEnvironment.vue'));

const user = ref(null);
const checking = ref(true);
const health = ref(null);
const role = ref('teacher');
const password = ref('');
const loginBusy = ref(false);
const loginError = ref('');
const expired = ref(false);
const route = ref(readPage());
const status = ref(null);
const statusError = ref('');
const camera = ref(null);
const cameraError = ref('');
const feedback = ref(null);
const busy = ref('');
const confirmation = ref(null);
const confirmDialog = ref(null);
const sessionDialog = ref(null);
const sessionPassword = ref(null);
const main = ref(null);
const lifetime = new AbortController();
let statusPoll, cameraPoll, feedbackTimer, polling = false, fetchingPhoto = false, inFlight;

const demo = computed(() => health.value?.demo === true);
const sample = computed(() => status.value?.online ? status.value.sample : null);
const currentPage = computed(() => pages.find(page => page.id === route.value));
const connection = computed(() => statusError.value ? '服务连接异常' : !status.value ? '连接中' : !status.value.enabled ? '主板未配置' : status.value.online ? '主板在线' : '主板离线');

function updateRoute() {
  route.value = readPage();
  feedback.value = null;
  window.scrollTo(0, 0);
  nextTick(() => main.value?.focus({ preventScroll: true }));
  if (route.value === 'camera') {
    void refreshCamera();
    void refreshHealth().catch(() => {});
  }
}

function showMessage(text, error = false) {
  if (!text) return;
  clearTimeout(feedbackTimer);
  feedback.value = { text, error };
  if (!error) feedbackTimer = setTimeout(() => { feedback.value = null; }, 5000);
}

async function refreshStatus() {
  if (!user.value || expired.value || lifetime.signal.aborted) return;
  if (polling) return inFlight;
  polling = true;
  inFlight = (async () => {
    try {
      status.value = await api('/aquaponics/status', undefined, 'GET', {
        signal: AbortSignal.any([lifetime.signal, AbortSignal.timeout(3800)]),
      });
      statusError.value = '';
    } catch (error) {
      if (lifetime.signal.aborted) return;
      status.value = null;
      statusError.value = error.message;
    } finally {
      polling = false;
    }
  })();
  return inFlight;
}

async function refreshCamera() {
  if (!user.value || expired.value || fetchingPhoto || lifetime.signal.aborted || !['aquaponics', 'camera'].includes(route.value)) return;
  fetchingPhoto = true;
  try {
    camera.value = await rackCamera(AbortSignal.any([lifetime.signal, AbortSignal.timeout(3500)]));
    cameraError.value = '';
  } catch (error) {
    if (lifetime.signal.aborted) return;
    camera.value = null;
    cameraError.value = error.message;
  } finally {
    fetchingPhoto = false;
  }
}

async function refreshHealth() {
  health.value = await api('/health', undefined, 'GET', { signal: AbortSignal.any([lifetime.signal, AbortSignal.timeout(4500)]) });
}

async function signIn() {
  loginBusy.value = true;
  loginError.value = '';
  try {
    user.value = await api('/session', { role: role.value, password: password.value });
    expired.value = false;
    sessionDialog.value?.close();
    password.value = '';
    await refreshStatus();
    await refreshCamera();
  } catch (error) {
    loginError.value = error.message;
  } finally {
    loginBusy.value = false;
  }
}

async function signOut() {
  try {
    await api('/session', undefined, 'DELETE');
    user.value = status.value = camera.value = feedback.value = null;
  } catch (error) {
    showMessage(error.message, true);
  }
}

async function sendCommand(action) {
  busy.value = action;
  try {
    await api('/aquaponics/control', { action, confirmed: true });
    showMessage(`${actions[action]}已提交，可在近期指令中查看进度。`);
  } catch (error) {
    showMessage(error.message, true);
  } finally {
    await refreshStatus();
    if (busy.value === action) busy.value = '';
  }
}

async function requestCommand(action, label = actions[action]) {
  if (!status.value?.allowed_actions?.includes(action) || (busy.value && action !== 'S')) return;
  if (['S', 'B', 'F'].includes(action)) {
    await sendCommand(action);
    return;
  }
  confirmation.value = { action, label };
  await nextTick();
  confirmDialog.value?.showModal();
}

function confirmCommand() {
  const action = confirmation.value?.action;
  confirmDialog.value?.close();
  if (action) void sendCommand(action);
}

onMounted(async () => {
  window.addEventListener('hashchange', updateRoute);
  setSessionRecovery(() => {
    if (user.value && !expired.value) {
      expired.value = true;
      confirmDialog.value?.close();
      sessionDialog.value?.showModal();
      void nextTick(() => sessionPassword.value?.focus());
    }
    return false;
  });
  statusPoll = setInterval(refreshStatus, 1000);
  cameraPoll = setInterval(refreshCamera, 2600);
  try {
    await refreshHealth();
    user.value = await api('/session', undefined, 'GET', { signal: lifetime.signal });
    role.value = user.value.role;
    await refreshStatus();
    await refreshCamera();
  } catch (error) {
    if (error.status !== 401) loginError.value = error.message;
  } finally {
    checking.value = false;
  }
});

onBeforeUnmount(() => {
  window.removeEventListener('hashchange', updateRoute);
  clearInterval(statusPoll);
  clearInterval(cameraPoll);
  clearTimeout(feedbackTimer);
  lifetime.abort();
  setSessionRecovery(null);
});
</script>

<template>
  <div class="workbench">
    <div v-if="!user" class="rack-login">
      <section class="login-art">
        <i class="ri-plant-line" aria-hidden="true" />
        <h1>鱼菜共养工作台</h1>
        <p>查看种植箱、鱼缸和水循环设备。</p>
      </section>
      <form class="login-form" @submit.prevent="signIn">
        <h2>登录工作台</h2>
        <label for="rack-role">身份</label>
        <select id="rack-role" v-model="role"><option value="teacher">教师</option><option value="admin">管理员</option><option value="student">学生</option><option value="parent">家长</option></select>
        <template v-if="!demo"><label for="rack-password">密码</label><input id="rack-password" v-model="password" type="password" required autocomplete="current-password"></template>
        <p v-if="loginError" class="inline-alert" role="alert">{{ loginError }}</p>
        <button class="button primary" :disabled="checking || loginBusy">{{ checking ? '正在连接' : loginBusy ? '正在登录' : '登录' }}</button>
      </form>
    </div>

    <template v-else>
      <button class="skip-link" @click="main?.focus()">跳到主要内容</button>
      <aside class="rack-sidebar">
        <a href="#aquaponics" class="rack-brand"><span class="brand-mark"><i class="ri-plant-line" aria-hidden="true" /></span><span><strong>鱼菜共养</strong><small>循环水生态工作台</small></span></a>
        <nav class="rack-nav" aria-label="工作台导航">
          <a v-for="page in pages" :key="page.id" :href="'#' + page.id" :aria-current="route === page.id ? 'page' : undefined" :title="page.name">
            <i :class="'ri-' + page.icon" aria-hidden="true" /><span>{{ page.name }}</span>
          </a>
        </nav>
        <div class="rack-account"><i class="ri-user-3-line" aria-hidden="true" /><span>{{ user.name }}</span><button class="icon-button" aria-label="退出登录" title="退出登录" @click="signOut"><i class="ri-logout-box-r-line" aria-hidden="true" /></button></div>
      </aside>

      <div class="rack-shell">
        <header class="rack-topbar">
          <div class="breadcrumb"><span>鱼菜共养</span><i class="ri-arrow-right-s-line" aria-hidden="true" /><strong>{{ currentPage.name }}</strong></div>
          <div class="rack-head-status"><span class="connection" :class="{ online: status?.online }"><b />{{ connection }}</span><time v-if="status?.received_at" :datetime="status.received_at">最新数据 {{ dateTime(status.received_at, true) }}</time><button class="icon-button mobile-logout" aria-label="退出登录" @click="signOut"><i class="ri-logout-box-r-line" aria-hidden="true" /></button></div>
        </header>
        <main ref="main" class="rack-main" tabindex="-1">
          <RackOverview v-if="route === 'aquaponics'" :sample="sample" :status="status" :camera="camera" :camera-error="cameraError" :status-error="statusError" />
          <RackEnvironment v-else-if="route === 'environment'" :sample="sample" :received-at="status?.received_at" />
          <RackControls v-else-if="route === 'control'" :sample="sample" :status="status" :busy="busy" :status-error="statusError" @command="requestCommand" />
          <RackImaging v-else-if="route === 'camera'" :sample="sample" :camera="camera" :camera-error="cameraError" :model="health?.model" :can-edit="user.role !== 'parent'" @refresh="refreshCamera" @notice="showMessage" @model-refresh="refreshHealth().catch(() => {})" />
          <Assistant v-else rack @error="showMessage($event, true)" />
        </main>
      </div>

      <dialog ref="confirmDialog" class="rack-dialog" aria-labelledby="command-title" @close="confirmation=null">
        <form v-if="confirmation" @submit.prevent="confirmCommand">
          <h2 id="command-title">{{ confirmation.label }}</h2>
          <p>确认后会向鱼菜共养台架发送指令。运行状态以主板随后回传的输出为准。</p>
          <div class="dialog-actions"><button type="button" class="button" autofocus @click="confirmDialog.close()">取消</button><button class="button primary">确认发送</button></div>
        </form>
      </dialog>

      <dialog ref="sessionDialog" class="rack-dialog session-dialog" aria-labelledby="session-title" @cancel.prevent>
        <form v-if="expired" class="login-form" @submit.prevent="signIn">
          <h2 id="session-title">请重新登录</h2>
          <label for="rack-password-again">{{ user.name }}密码</label><input id="rack-password-again" ref="sessionPassword" v-model="password" type="password" required autocomplete="current-password">
          <p v-if="loginError" class="inline-alert" role="alert">{{ loginError }}</p>
          <button class="button primary" :disabled="loginBusy">{{ loginBusy ? '正在登录' : '登录' }}</button>
        </form>
      </dialog>

      <div v-if="feedback" class="rack-toast" :class="{ danger: feedback.error }" :role="feedback.error ? 'alert' : 'status'">
        <i :class="feedback.error ? 'ri-error-warning-line' : 'ri-information-line'" aria-hidden="true" />{{ feedback.text }}<button class="icon-button" aria-label="关闭提示" @click="feedback=null"><i class="ri-close-line" aria-hidden="true" /></button>
      </div>
    </template>
  </div>
</template>
