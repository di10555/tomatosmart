#pragma once

constexpr char setupHead[] = R"HTML(<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>鱼菜共养 · 台架配网</title><style>
*{box-sizing:border-box}body{margin:0;background:#eff5f2;color:#16372c;font:16px system-ui,sans-serif}
main{width:min(100% - 2rem,36rem);margin:clamp(1rem,5vh,3rem) auto;padding:clamp(1rem,4vw,2rem);background:#fff;border:1px solid #d5e7df;border-radius:18px}
h1{margin:0 0 .75rem;font-size:1.65rem}p{line-height:1.55}form{display:grid;gap:.8rem}label{display:grid;gap:.35rem;font-weight:650}
input,button{min-height:44px;border-radius:8px;font:inherit}input{width:100%;padding:.55rem .65rem;border:1px solid #92aba0;color:#16372c}
input:focus-visible,button:focus-visible,a:focus-visible{outline:3px solid #156c93;outline-offset:2px}
small{color:#496558;font-weight:400;line-height:1.4}.notice{background:#e7f5ed;border-radius:8px;padding:.65rem .75rem}.error{background:#fff0ed;color:#8a2925}
.check{display:flex;align-items:center;font-size:.9rem}.check input{width:1.1rem;margin:0 .25rem 0 0}.row{display:grid;grid-template-columns:minmax(0,1fr) 6.5rem;gap:.65rem}
button{background:#08745b;border:0;color:white;font-weight:700;padding:.7rem;cursor:pointer}a{color:#065946}
</style></head><body><main><h1>台架配网</h1>)HTML";

constexpr char setupForm[] = R"HTML(<form method="post" action="/save" autocomplete="off">
<input type="hidden" name="token" value="%TOKEN%">
<label>目标 Wi‑Fi 名称（SSID）<input name="ssid" value="%SSID%" maxlength="32" required autocapitalize="off" spellcheck="false"><small>填写路由器或手机热点的 2.4 GHz 网络名称。</small></label>
<label>目标 Wi‑Fi 密码<input name="password" type="password" maxlength="64" autocomplete="new-password"><small>%PASSWORD_HINT%</small></label>
<label class="check"><input type="checkbox" name="open" value="1">这个目标 Wi‑Fi 没有密码</label>
<div class="row"><label>部署电脑 IP 或主机名<input name="host" value="%HOST%" maxlength="253" required autocapitalize="off" spellcheck="false" placeholder="192.168.1.100"></label>
<label>端口<input name="port" value="%PORT%" type="number" inputmode="numeric" min="1" max="65535" required></label></div>
<small>填运行鱼菜共养网页的电脑地址。端口通常为 5176。</small>
<label>台架设备密钥<input name="key" type="password" maxlength="128" autocomplete="new-password"><small>%KEY_HINT%</small></label>
<button type="submit">保存并重启台架</button></form>)HTML";
