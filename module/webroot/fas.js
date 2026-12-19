/* FAS-rs game controls. All reads and writes go through the module's root bridge. */
(function(){
  'use strict';
  const el = key => document.getElementById('fas-' + key);
  const buttons = Array.from(el('modes').querySelectorAll('button'));
  const modes = buttons.map(b => b.dataset.mode);
  const names = new Map(buttons.map(b => [b.dataset.mode, b.textContent]));
  const states = new Map(Object.entries({
    off:'已关闭', idle:'待机', starting:'正在启动', waiting:'等待游戏帧',
    sampling:'帧时间采样中', active:'正在调频', blocked:'已回退', error:'引擎异常'
  }));
  const rows = {};
  const defaults = {powersave:80, balance:90, performance:95, fast:95};
  let saved = null, dirty = false, busy = false;

  // These labels are fixed UI strings. Package names and runtime data are always text.
  for(const key of modes){
    const row = document.createElement('div');
    row.className = 'fas-profile';
    row.dataset.mode = key;
    row.innerHTML =
      '<div class="fas-grid"><b></b>' +
      '<input type="number" inputmode="decimal" min="0" max="10" step="0.01">' +
      '<input type="number" inputmode="decimal" min="45" max="105" step="0.001">' +
      '<label class="sw"><input type="checkbox"><i></i></label></div>' +
      '<label class="fas-extras">帧率覆盖<input type="text" placeholder="如 90:1,120:0.5" ' +
      'autocomplete="off" autocapitalize="off" autocorrect="off" spellcheck="false"></label>';
    row.querySelector('b').textContent = names.get(key);
    const [margin,temp,thermal,extras] = row.querySelectorAll('input');
    rows[key] = {margin,temp,thermal,extras};
    const labels = ['容许掉帧','核心温度阈值 °C','启用温控','帧率覆盖'];
    row.querySelectorAll('input').forEach((input,i) => {
      input.setAttribute('aria-label', names.get(key) + '档' + labels[i]);
    });
    thermal.onchange = () => { temp.disabled = !thermal.checked; };
    el('profiles').appendChild(row);
  }

  function controls(){
    const lock = busy || !saved;
    el('enabled').disabled = lock;
    el('enabled').checked = !!saved && saved.enabled === '1';
    for(const b of buttons){
      const on = !!saved && b.dataset.mode === saved.mode;
      b.classList.toggle('on', on);
      b.setAttribute('aria-pressed', String(on));
      b.disabled = lock;
    }
    el('fields').disabled = lock;
    el('save').disabled = el('undo').disabled = !dirty;
    el('reset').disabled = el('refresh').disabled = busy;
    el('dirty').hidden = !dirty;
  }

  function showState(data){
    const state = el('state');
    state.dataset.state = data.state;
    state.textContent = states.get(data.state) || '状态未知';
    const reason = data.reason && data.reason !== '-' ? data.reason : '';
    el('reason').textContent = reason === state.textContent ? '' : reason;
    const live = [];
    if(names.has(data.live_mode)) live.push('当前' + names.get(data.live_mode) + '档');
    if(Number(data.target) > 0) live.push('目标 ' + data.target + ' FPS');
    const pkg = data.pkg && data.pkg !== '-' ? data.pkg : '';
    el('live').textContent = [pkg,live.join(' · ')].filter(Boolean).join('\n');
    if(data.state === 'idle' && data.last_pkg){
      const last = [data.last_result];
      if(names.has(data.last_mode)) last.push(names.get(data.last_mode) + '档');
      if(Number(data.last_target) > 0) last.push('目标 ' + data.last_target + ' FPS');
      el('live').textContent = '最近一次 · ' + data.last_pkg + '\n' + last.filter(Boolean).join(' · ');
    }
  }

  function fillFields(){
    for(const key of modes){
      const [margin,temp,...overrides] = saved[key].split(',');
      const r = rows[key];
      r.margin.value = margin;
      r.thermal.checked = temp !== 'disabled';
      r.temp.disabled = !r.thermal.checked;
      r.temp.value = r.thermal.checked ? Number(temp) / 1000 : defaults[key];
      r.extras.value = overrides.join(',');
    }
    el('games').value = saved.games.join('\n');
    dirty = false;
  }

  function invalid(input,message){
    input.focus();
    throw new Error(message);
  }

  function margin(input,s,where){
    const v = s.trim();
    if(!/^(?:\d+|\d*\.\d{1,2})$/.test(v) || Number(v) > 10)
      invalid(input, where + '容许掉帧应为 0–10，最多两位小数');
    return String(Number(v));
  }

  // Game targets are an FPS list. Mode overrides pair the same keys with explicit margins.
  function fpsList(input,s,where,override){
    const parts = s.split(/[,，]/);
    if(parts.length > 16) invalid(input, where + '最多允许 16 组帧率');
    const used = new Set();
    return parts.map(part => {
      const pair = part.trim().split(/[:：]/);
      if(pair.length !== (override ? 2 : 1))
        invalid(input, where + (override ? '请使用 90:1,120:0.5 格式' : '请使用 30,60,90 格式'));
      const fps = Number(pair[0]);
      if(!/^\d+$/.test(pair[0].trim()) || fps < 15 || fps > 360)
        invalid(input, where + '帧率应为 15–360 的整数');
      if(used.has(fps)) invalid(input, where + '帧率重复（' + fps + '）');
      used.add(fps);
      return override ? fps + ':' + margin(input,pair[1],where) : fps;
    }).join(',');
  }

  function draft(){
    const config = {...saved, games:[]};
    for(const key of modes){
      const r = rows[key], where = names.get(key) + '档';
      const fields = [margin(r.margin,r.margin.value,where)];
      if(r.thermal.checked){
        if(!r.temp.value || !r.temp.validity.valid)
          invalid(r.temp, where + '温度应为 45–105 °C，最多三位小数');
        fields.push(Math.round(Number(r.temp.value) * 1000));
      }else fields.push('disabled');
      if(r.extras.value.trim()) fields.push(fpsList(r.extras,r.extras.value,where,true));
      config[key] = fields.join(',');
    }
    const games = el('games'), used = new Set();
    games.value.split('\n').forEach((line,i) => {
      if(!line.trim()) return;
      const where = '游戏第 ' + (i + 1) + ' 行';
      const pair = line.trim().split(/[=＝]/);
      const pkg = pair[0].trim();
      if(pair.length !== 2 || pkg.length > 127 || !/^[a-zA-Z0-9_]+(?:\.[a-zA-Z0-9_]+)+$/.test(pkg))
        invalid(games, where + '请填写正确的包名和帧率');
      if(used.has(pkg)) invalid(games, where + '包名重复');
      used.add(pkg);
      config.games.push(pkg + '=' + fpsList(games,pair[1],where,false));
    });
    return config;
  }

  function encode(config){
    const text = ['enabled','mode',...modes].map(k => k + '=' + config[k])
      .concat(config.games.map(line => 'game.' + line)).join('\n');
    // All config values are ASCII. Reserve room for the final LF added by api.sh.
    if(text.length + 1 > 60 * 1024) throw new Error('FAS-rs 配置超过 60 KiB，请精简游戏帧率列表');
    return text;
  }

  async function read(){
    const data = Object.create(null), games = [];
    const output = await api('fas_get');
    for(const line of output.split(/\r?\n/)){
      const eq = line.indexOf('=');
      if(eq <= 0) continue;
      if(line.startsWith('game.')) games.push(line.slice(5));
      else data[line.slice(0,eq)] = line.slice(eq+1);
    }
    if(!['0','1'].includes(data.enabled) || !names.has(data.mode) ||
       !modes.every(k => data[k] && data[k].includes(',')) || !data.state)
      throw new Error('FAS-rs 返回的配置或状态不完整');
    saved = {...data,games};
    // Keep an unfinished override intact when refreshing or switching the live profile.
    if(!dirty) fillFields();
    showState(data);
  }

  async function update(config,action){
    if(busy) return;
    busy = true;
    controls();
    let written = false;
    try{
      if(action){
        const result = action === 'reset' ? await api('fas_reset') : await api('fas_set',encode(config));
        if(result.trim() !== 'OK') throw new Error(result.trim() || '保存失败');
        written = true;
        saved = config;
        if(action === 'save' || action === 'reset') dirty = false;
        if(action === 'save') fillFields();
      }
      await read();
      if(written) toast(action === 'reset' ? '已恢复 FAS-rs 默认设置' :
                        action === 'save' ? '已保存高级设置' : '已保存 FAS-rs 开关和档位');
    }catch(error){
      const message = (written ? '已保存，刷新失败。' : '') + (error.message || '操作失败');
      showState({state:'error',reason:message});
      el('state').textContent = action && !written ? '设置失败' : '状态读取失败';
      toast(message,true);
    }finally{
      busy = false;
      controls();
    }
  }

  function insertGame(pkg){
    const box = el('games');
    let start = 0;
    for(const line of box.value.split('\n')){
      if(line.trim().split(/[=＝]/)[0].trim() === pkg){
        box.focus();
        box.setSelectionRange(start,start + line.length);
        return;
      }
      start += line.length + 1;
    }
    box.value = (box.value.trimEnd() ? box.value.trimEnd() + '\n' : '') + pkg + '=60';
    dirty = true;
    controls();
    box.focus();
    box.setSelectionRange(box.value.length - 2,box.value.length);
  }

  el('pick').onclick = () => {
    const list = el('picker');
    list.hidden = !list.hidden;
    el('pick').setAttribute('aria-expanded',String(!list.hidden));
    if(list.hidden) return;
    list.textContent = '';
    // Reuse the installed games already listed by DragonFreq. No second package query.
    document.querySelectorAll('#glist .pk[data-pkg]').forEach(game => {
      const pkg = game.dataset.pkg;
      const b = document.createElement('button');
      b.type = 'button';
      b.textContent = game.querySelector('.nm .t').textContent;
      if(b.textContent !== pkg){
        const hint = document.createElement('small');
        hint.textContent = pkg;
        b.appendChild(hint);
      }
      b.onclick = () => {
        list.hidden = true;
        el('pick').setAttribute('aria-expanded','false');
        insertGame(pkg);
      };
      list.appendChild(b);
    });
    if(!list.children.length) list.textContent = '未找到已安装的白名单游戏，可手动输入包名。';
  };

  el('enabled').onchange = e => update({...saved,enabled:e.target.checked ? '1' : '0'},'switch');
  for(const b of buttons){
    b.onclick = () => {
      if(saved && saved.mode !== b.dataset.mode) update({...saved,mode:b.dataset.mode},'switch');
    };
  }
  el('fields').oninput = () => { dirty = true; controls(); };
  el('save').onclick = () => {
    try{ update(draft(),'save'); } catch(error){ toast(error.message,true); }
  };
  el('undo').onclick = () => { fillFields(); controls(); };
  el('reset').onclick = () => {
    if(confirm('恢复 FAS-rs 默认设置？这会关闭游戏调频，清除自定义帧率及未保存的修改。龙频白名单和其他配置将保留。'))
      update(null,'reset');
  };
  window.refreshDragonFas = () => update();
  el('refresh').onclick = window.refreshDragonFas;
  controls();
})();
