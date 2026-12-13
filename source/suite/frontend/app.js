(function (global) {
  'use strict';
  const PROTOCOL = 1;
  const MODES = { press: 0x1000, release: 0x2000, hold: 0x3000 };
  const TYPES = new Set(['toggle','choice','text','number','range','button','label','heading','hotkey']);
  const aliases = { checkbox: 'toggle', select: 'choice', combobox: 'choice', list: 'choice', slider: 'range', tab: 'choice' };
  const pageKey = (module, category = 0) => module === 2 ? `2/${category}` : String(module);
  const controlKey = (module, id) => `${module}:${id}`;
  const safeInteger = value => Number.isSafeInteger(value) && value >= 0;
  // Enter/Escape may belong to an IME candidate, not to this editor.
  const composingKey = event => event.isComposing === true || event.keyCode === 229;
  function placeAfter(container,node,after) { if(node.parentNode!==container || node.previousSibling!==after) container.insertBefore(node,after?after.nextSibling:container.firstChild); }
  function validText(value,maxBytes=65536) {
    if (typeof value !== 'string') return false;
    let bytes=0;
    for(let index=0;index<value.length;index++) {
      const point=value.charCodeAt(index);
      if(point===0) return false;
      if(point>=0xd800 && point<=0xdbff) { const low=value.charCodeAt(++index); if(!(low>=0xdc00 && low<=0xdfff)) return false; bytes+=4; }
      else if(point>=0xdc00 && point<=0xdfff) return false;
      else bytes+=point<0x80?1:point<0x800?2:3;
      if(bytes>maxBytes) return false;
    }
    return true;
  }
  const stateCategory = message => message.module === 2 ? Number(String(message.page || '').match(/(?:^|\/)([1-7])$/)?.[1] || message.category || 0) : 0;
  const DEBUG_STATES = new Set(['ready','blocked','unknown','unused']);
  const DEBUG_HOOKS = new Set(['na','inactive','installed','pending','conflict','unknown']);
  const DEBUG_STALE_MS = 5000;
  const uint32 = value => Number.isInteger(value) && value >= 0 && value <= 4294967295;
  const debugText = value => typeof value === 'string' ? value : '';
  function canonicalDebug(value) {
    if (!value || value.present !== true) return null;
    const valid = uint32(value.siteId) && uint32(value.address) && uint32(value.ageMs);
    return Object.freeze({present:true,siteId:uint32(value.siteId)?value.siteId:0,address:uint32(value.address)?value.address:0,
      kind:debugText(value.kind),purpose:debugText(value.purpose),features:debugText(value.features),
      state:DEBUG_STATES.has(value.state)?value.state:'unknown',detail:debugText(value.detail),
      hook:DEBUG_HOOKS.has(value.hook)?value.hook:'unknown',ageMs:uint32(value.ageMs)?value.ageMs:0,sampled:valid && value.sampled===true});
  }
  const debugAddress = value => `0x${(uint32(value)?value:0).toString(16).toUpperCase().padStart(8,'0')}`;
  function debugStatus(control,receivedAt=Date.now(),now=Date.now(),current=true) {
    const d=control.debug || {}, elapsed=Math.max(0,now-receivedAt), ageMs=(d.ageMs || 0)+elapsed;
    const sampled=d.sampled===true, stale=sampled && ageMs>DEBUG_STALE_MS;
    const state=d.state==='unused'?'unused':!current || !sampled || stale?'unknown':DEBUG_STATES.has(d.state)?d.state:'unknown';
    const call=['call','native','native-call'].includes(d.kind) || d.hook==='na';
    const label=state==='ready'?(call?'可调用':'已就绪'):state==='blocked'?'受阻':state==='unused'?'未使用':!current?'等待当前页状态':stale?'观测已过期':sampled?'状态待确认':'尚未观测';
    const hook=d.hook==='na'?'na':!current || !sampled || stale?'unknown':DEBUG_HOOKS.has(d.hook)?d.hook:'unknown';
    const hookLabel={na:'无需 Hook',inactive:'Hook 未启用',installed:'Hook 已安装',pending:'Hook 等待处理',conflict:'Hook 冲突',unknown:'Hook 尚未观测'}[hook];
    return {state,label,hook,hookLabel,ageMs,sampled,stale,tone:state==='ready'?'ready':state==='blocked'?'blocked':'neutral'};
  }
  const debugKindLabel = kind => ({call:'原生调用',native:'原生调用','native-call':'原生调用',patch:'指令修改',breakpoint:'硬件断点',system:'Windows 消息入口'})[kind] || kind;
  const debugToggleLabel = (control,pending=false) => control.debug?.kind==='system'?'无需签名校验':control.debug?.state==='unused'?'本版本未启用':pending?'等待应用':control.checked?'校验开启':'校验关闭';
  function filterDebugControls(controls,{search='',group='',state='',receivedAt=Date.now(),now=Date.now(),current=true}={}) {
    const query=search.trim().toLocaleLowerCase();
    return controls.filter(control=>{
      if (!control.visible || !control.debug?.present) return false;
      const d=control.debug, status=debugStatus(control,receivedAt,now,current);
      if (group && (control.group || '未分组')!==group) return false;
      if (state==='unchecked' ? control.checked : state==='attention' ? !(status.state==='blocked' || status.hook==='conflict' || status.stale) : state && status.state!==state) return false;
      return !query || fuzzyMatch(query,[control.label,control.group,debugAddress(d.address),String(d.address),d.kind,d.purpose,d.features,d.detail,status.label,status.hookLabel]);
    });
  }
  function canonical(control) {
    if (!control || !safeInteger(control.id) || !control.id || control.id>4294967295) return null;
    const type = aliases[control.type] || control.type;
    const result = { ...control, type: TYPES.has(type) ? type : 'label', label: String(control.label || ''), text: String(control.text || ''), group: String(control.group || ''), hint: String(control.hint || ''),
      section: String(control.section || ''), featureId: uint32(control.featureId) ? control.featureId : 0,
      options: Array.isArray(control.options) ? control.options.map(String).slice(0, 65536) : [],
      optionDescriptions: Array.isArray(control.optionDescriptions) ? control.optionDescriptions.map(String).slice(0, Array.isArray(control.options) ? control.options.length : 0) : [],
      optionEnabled: Array.isArray(control.optionEnabled) ? control.optionEnabled.map(value => value !== false).slice(0, 65536) : [],
      selected: Number.isInteger(control.selected) ? control.selected : -1, checked: Boolean(control.checked), enabled: control.enabled !== false,
      visible: control.visible !== false, readonly: Boolean(control.readonly), runtimeError: Boolean(control.runtimeError), groupHeader: Boolean(control.groupHeader), collapsible: Boolean(control.collapsible), collapsedDefault: Boolean(control.collapsedDefault), immediate: Boolean(control.immediate), min: Number.isFinite(control.min) ? control.min : 0,
      actionRole: ['primary','secondary','danger'].includes(control.actionRole) ? control.actionRole : 'secondary',
      max: Number.isFinite(control.max) ? control.max : 100, step: Number.isFinite(control.step) && control.step > 0 ? control.step : 1,
      row: Number.isFinite(control.row) ? control.row : 0, column: Number.isFinite(control.column) ? control.column : 0, presentation: String(control.presentation || ''), debug: canonicalDebug(control.debug) };
    if (!TYPES.has(type)) { result.readonly = true; result.hint ||= '此设置目前仅供查看。'; }
    return Object.freeze(result);
  }
  function actualValue(control, action) {
    if (action === 'toggle') return control.checked;
    if (action === 'select' || action === 'hotkey') return control.selected;
    if (action === 'range') { const text = control.text.trim(), value = Number(text); return text && Number.isFinite(value) ? value : control.selected >= 0 ? control.selected : control.min; }
    return control.text;
  }
  class ConsoleStore {
    constructor(send = () => {}, changed = () => {}, options = {}) {
      this.send = send; this.changed = changed; this.pages = new Map(); this.pending = new Map(); this.drafts = new Map(); this.errors = new Map(); this.generation = new Map();
      this.current = { module: 0, category: 0 }; this.shell = { version: '1.0.41-pre.9', modules: [], closing: false }; this.seq = options.initialSeq ?? Date.now() * 1024; this.connected = false; this.closed = false; this.notice=''; this.configRetryPending=0;
      if (!safeInteger(this.seq) || this.seq > Number.MAX_SAFE_INTEGER - 1024) throw new RangeError('Invalid initial action sequence');
    }
    emit(message) { this.send({ ...message, protocol: PROTOCOL }); }
    ready() { this.emit({ kind: 'ready' }); }
    navigate(module, category = 0, pageIndex = null) {
      if (!Number.isInteger(module) || module < 0 || module > 2 || (module === 2 && (!Number.isInteger(category) || category < 1 || category > 7))) return false;
      this.current = { module, category: module === 2 ? category : 0 };
      this.emit({ kind: 'navigate', ...this.current, ...(Number.isInteger(pageIndex) ? {pageIndex} : {}) }); this.changed('navigate'); return true;
    }
    get state() { return this.pages.get(pageKey(this.current.module, this.current.category)) || null; }
    getControl(id) { return this.state?.controls.find(control => control.id === id) || null; }
    receive(message) {
      if (!message || typeof message !== 'object' || message.protocol !== PROTOCOL) return false;
      if(message.kind==='close-check') {
        if(!safeInteger(message.seq) || !message.seq) return false;
        this.emit({kind:'close',seq:message.seq,unsubmitted:this.unsubmittedCount()});
        return true;
      }
      if (message.kind === 'shell') {
        this.connected = true; this.shell = { ...this.shell, ...message, modules: Array.isArray(message.modules) ? message.modules : this.shell.modules }; this.closed = Boolean(message.closing);
        if(!this.shell.config?.failed || (safeInteger(this.shell.config?.retrySeq) && this.shell.config.retrySeq>=this.configRetryPending)) this.configRetryPending=0;
        this.changed('shell'); return true;
      }
      if (message.kind === 'state') {
        if (!safeInteger(message.module) || message.module > 2 || !safeInteger(message.generation) || !message.generation || !safeInteger(message.revision) || !Array.isArray(message.controls) || message.controls.length > 10000) return false;
        if (message.generation < (this.generation.get(message.module) || 0)) return false;
        const category = stateCategory(message); if (message.module === 2 && (category < 1 || category > 7)) return false;
        const key = pageKey(message.module, category), previous = this.pages.get(key);
        if (previous && previous.generation === message.generation && previous.revision >= message.revision) return false;
        const controls = message.controls.map(canonical);
        if (controls.some(control => !control) || new Set(controls.map(control => control.id)).size !== controls.length) return false;
        const ids=new Map(controls.map(control=>[control.id,control]));
        if(previous) for(const old of previous.controls) if(!ids.has(old.id)) {
          const removedKey=controlKey(message.module,old.id);
          let changed=false;
          if(this.pending.get(removedKey)?.page===key) {this.pending.delete(removedKey);changed=true;}
          if(this.drafts.get(removedKey)?.page===key) {this.drafts.delete(removedKey);changed=true;}
          if(changed) this.notice='部分设置已更新，相关操作未能确认；请检查当前值后重试。';
          this.errors.delete(removedKey);
        }
        if (message.generation > (this.generation.get(message.module) || 0)) {
          let unconfirmed=false;
          this.generation.set(message.module, message.generation);
          for (const [key, pending] of this.pending) if (pending.module === message.module) {
            if(pending.action==='text' && !this.drafts.has(key) && (pending.page!==pageKey(message.module,category) || ids.get(pending.id)?.text!==pending.value)) this.drafts.set(key,{value:pending.value,editing:false,page:pending.page});
            this.pending.delete(key);unconfirmed=true;
          }
          for (const [key,draft] of this.drafts) if (key.startsWith(`${message.module}:`) && draft.page===pageKey(message.module,category)) { const control=ids.get(Number(key.split(':')[1])); if(!control || !['text','number','choice','range'].includes(control.type) || control.readonly) { this.drafts.delete(key); unconfirmed=true; } }
          for (const [key] of this.errors) if (key.startsWith(`${message.module}:`)) this.errors.delete(key);
          if(unconfirmed) this.notice='设置列表已更新，部分操作未能确认；请检查当前值后重试。';
        }
        const state = Object.freeze({ ...message, page: key, controls: Object.freeze(controls), title: String(message.title || ''), status: String(message.status || ''), receivedAt: Date.now() });
        this.pages.set(key, state); this.connected = true;
        for (const control of controls) {
          const key = controlKey(message.module, control.id), pending = this.pending.get(key);
          if (pending && pending.generation === message.generation && message.revision > pending.revision) {
            pending.observedRevision=message.revision;
            // A matching value may come from an unrelated earlier capture.
            // Only this request's receipt can certify that it ran; native ACK
            // batching can deliver that receipt after the corresponding state.
            if(pending.acknowledged && (pending.requiredRevision>0 ? message.revision>=pending.requiredRevision : !['press','activate'].includes(pending.action))) this.pending.delete(key);
          }
        }
        this.changed('state'); return true;
      }
      if (message.kind === 'ack') {
        if (typeof message.ok !== 'boolean') return false;
        const key = controlKey(message.module, message.id), pending = this.pending.get(key);
        if (!pending || message.seq !== pending.seq || message.generation !== pending.generation) return false;
        if (message.ok) {
          pending.acknowledged=true;pending.requiredRevision=safeInteger(message.revision)?message.revision:0;
          const currentPage=this.pages.get(pending.page),current=currentPage?.controls.find(control=>control.id===message.id);
          if(pending.requiredRevision>0 ? currentPage?.generation===pending.generation && currentPage.revision>=pending.requiredRevision : pending.action==='press' || pending.action==='activate' || (current && actualValue(current,pending.action)===pending.value) || pending.observedRevision>pending.revision) this.pending.delete(key);
        }
        else { this.pending.delete(key); this.errors.set(key, String(message.error || '操作未完成，请重试。')); }
        this.changed(message.ok ? 'ack' : 'error'); return true;
      }
      return false;
    }
    unsubmittedCount() {
      let count=Math.min(10000,this.pending.size);const indexes=new Map();
      // Focus owns a draft so live updates cannot overwrite an editor. An
      // unchanged draft is not an unsaved edit; unknown/retired pages remain
      // conservative. Index each referenced page once for the close check.
      for(const [key,draft]of this.drafts) {
        if(count>=10000)break;
        if(!indexes.has(draft.page)) {
          const page=this.pages.get(draft.page);indexes.set(draft.page,page && page.generation===this.generation.get(page.module)?new Map(page.controls.map(control=>[controlKey(page.module,control.id),control])):null);
        }
        const control=indexes.get(draft.page)?.get(key);
        if(!control || !['text','number','choice','range'].includes(control.type) || actualValue(control,control.type==='range'?'range':'text')!==draft.value)count++;
      }
      return count;
    }
    beginEdit(id) { const control = this.getControl(id); if (!control) return; const key = controlKey(this.current.module, id); if (!this.drafts.has(key)) this.drafts.set(key, { value: control.text, editing: true,page:this.state.page }); else this.drafts.get(key).editing = true; this.changed('draft'); }
    draft(id, value) { const key = controlKey(this.current.module, id); this.drafts.set(key, { value, editing: true,page:this.state?.page }); }
    cancelEdit(id) { const key=controlKey(this.current.module,id);this.drafts.delete(key);this.errors.delete(key);this.changed('draft'); }
    commit(id, action = 'text') {
      const key = controlKey(this.current.module, id), draft = this.drafts.get(key); if (!draft) return false;
      const control = this.getControl(id); if (!control) return false;
      if(actualValue(control,action)===draft.value) { this.drafts.delete(key); this.changed('draft'); return false; }
      if(this.act(id,action,draft.value)) { this.drafts.delete(key); return true; }
      draft.editing=false; return false;
    }
    act(id, action, value) {
      const state = this.state, control = this.getControl(id); if (!state || !control || !control.enabled || !control.visible || this.closed || state.generation!==this.generation.get(state.module)) return false;
      const expected = { toggle: 'toggle', select: 'choice', activate: 'choice', range: 'range', press: 'button', hotkey: 'hotkey' };
      if (expected[action] && control.type !== expected[action]) return false;
      if (action === 'text' && (!['text','number','choice'].includes(control.type) || control.readonly)) return false;
      if (action === 'activate' && control.presentation !== 'list') return false;
      if (['select','activate'].includes(action) && (!Number.isInteger(value) || value < 0 || value >= control.options.length || control.optionEnabled[value] === false)) return false;
      if (action === 'toggle' && typeof value !== 'boolean') return false;
      if (['range','hotkey'].includes(action) && (!Number.isSafeInteger(value) || (action === 'hotkey' && (value < 0 || value > 65535)))) return false;
      if (action==='range' && (value < -2147483648 || value > 2147483647)) return false;
      if (action === 'text' && !validText(value)) { this.errors.set(controlKey(state.module,id),'文本过长或包含不支持的字符，编辑内容尚未提交。'); this.changed('error'); return false; }
      if (!['toggle','select','activate','range','press','hotkey','text'].includes(action)) return false;
      if (control.immediate && this.isPending(id)) return false;
      if (this.seq >= Number.MAX_SAFE_INTEGER) return false;
      const seq = this.seq+1, key = controlKey(state.module, id);
      const message = { kind: 'action', module: state.module, generation: state.generation, id, seq, action };
      if (action !== 'press') message.value = value;
      if (control.immediate) message.inputTime = Date.now();
      if(!validText(JSON.stringify({...message,protocol:PROTOCOL}),262144)) {this.errors.set(key,'编辑内容超过可发送长度，尚未提交。');this.changed('error');return false;}
      this.seq=seq;this.pending.set(key, { module: state.module, generation: state.generation, page:state.page,id,seq, action, value, revision: state.revision, sentAt: Date.now(), acknowledged: false, observedRevision:0,requiredRevision:0 }); this.errors.delete(key); this.notice='';
      this.emit(message); this.changed('action'); return true;
    }
    value(control, action) { const key = controlKey(this.current.module, control.id), draft = this.drafts.get(key), pending = this.pending.get(key); if (draft && (action === 'text' || action === 'range')) return draft.value; if (pending && pending.action === action) return pending.value; return actualValue(control, action); }
    error(id) { return this.errors.get(controlKey(this.current.module, id)) || ''; }
    isPending(id) { return this.pending.has(controlKey(this.current.module, id)); }
    retryConfig() {
      if(!this.connected || !this.shell.config?.failed || !this.shell.config.canRetry || this.configRetryPending || this.seq>=Number.MAX_SAFE_INTEGER) return false;
      this.configRetryPending=++this.seq; this.emit({kind:'config-retry',seq:this.configRetryPending}); this.changed('config-retry'); return true;
    }
    canReconnect() {
      return !this.closed && this.shell.servicesReady===true && this.shell.modules.some(module => module.module===2 && module.ready);
    }
    reconnect() {
      if (!this.canReconnect()) return false;
      this.emit({kind:'reconnect'});
      return true;
    }
    enable(module, enabled) { if (!Number.isInteger(module) || module < 0 || module > 1 || typeof enabled !== 'boolean') return false; this.emit({ kind: 'module', module, enabled }); return true; }
  }
  const SPECIAL_KEYS = { Backspace: 8, Tab: 9, Enter: 13, Shift: 16, Control: 17, Alt: 18, Pause: 19, CapsLock: 20, Escape: 27, Space: 32, PageUp: 33, PageDown: 34, End: 35, Home: 36, ArrowLeft: 37, ArrowUp: 38, ArrowRight: 39, ArrowDown: 40, Insert: 45, Delete: 46, NumpadMultiply: 106, NumpadAdd: 107, NumpadSubtract: 109, NumpadDecimal: 110, NumpadDivide: 111, NumLock: 144, ScrollLock: 145, Semicolon: 186, Equal: 187, Comma: 188, Minus: 189, Period: 190, Slash: 191, Backquote: 192, BracketLeft: 219, Backslash: 220, BracketRight: 221, Quote: 222 };
  function virtualKey(event) { if (Number.isInteger(event.keyCode) && event.keyCode > 0 && event.keyCode <= 255 && event.keyCode !== 229) return event.keyCode; const code = event.code || ''; if (/^Key[A-Z]$/.test(code)) return code.charCodeAt(3); if (/^Digit[0-9]$/.test(code)) return code.charCodeAt(5); if (/^F(?:[1-9]|1[0-9]|2[0-4])$/.test(code)) return 111 + Number(code.slice(1)); if (/^Numpad[0-9]$/.test(code)) return 96 + Number(code.slice(6)); return SPECIAL_KEYS[code] || SPECIAL_KEYS[event.key] || (event.key?.length === 1 ? event.key.toUpperCase().charCodeAt(0) : 0); }
  function encodeHotkey(event, previous = 0) { if (composingKey(event) || event.metaKey) return null; const vk = virtualKey(event); if (!vk || vk > 255) return null; let mods = (event.shiftKey ? 0x100 : 0) | (event.ctrlKey ? 0x200 : 0) | (event.altKey ? 0x400 : 0); if (vk === 16) mods &= ~0x100; if (vk === 17) mods &= ~0x200; if (vk === 18) mods &= ~0x400; return (previous & 0xb000) | mods | vk; }
  function keyName(value) { const vk = value & 255; if (!vk) return '未绑定'; const names = { 1:'鼠标左键',2:'鼠标右键',4:'鼠标中键',5:'鼠标侧键 1',6:'鼠标侧键 2',8:'Backspace',9:'Tab',13:'Enter',16:'Shift',17:'Ctrl',18:'Alt',19:'Pause',20:'Caps Lock',27:'Esc',32:'Space',33:'Page Up',34:'Page Down',35:'End',36:'Home',37:'←',38:'↑',39:'→',40:'↓',45:'Insert',46:'Delete',106:'Num *',107:'Num +',108:'Num 分隔',109:'Num -',110:'Num .',111:'Num /',144:'Num Lock',145:'Scroll Lock',186:';',187:'=',188:',',189:'-',190:'.',191:'/',192:'`',219:'[',220:'\\',221:']',222:"'" }; const prefix = []; if ((value & 0x200) && vk !== 17) prefix.push('Ctrl'); if ((value & 0x100) && vk !== 16) prefix.push('Shift'); if ((value & 0x400) && vk !== 18) prefix.push('Alt'); const name = names[vk] || (vk >= 112 && vk <= 135 ? `F${vk - 111}` : vk >= 96 && vk <= 105 ? `Num ${vk - 96}` : (vk>=48 && vk<=57 || vk>=65 && vk<=90) ? String.fromCharCode(vk) : `VK ${vk}`); return [...prefix, name].join(' + '); }
  const debugToolControls = controls => controls.filter(control => control.visible && !control.debug?.present);
  // Case/width-insensitive, unordered keywords and in-order partial characters.
  function fuzzyMatch(query,fields) {
    const normalize=value=>String(value??'').normalize('NFKC').toLocaleLowerCase();
    const tokens=normalize(query).trim().split(/\s+/).filter(Boolean);
    const haystacks=fields.map(normalize);
    return tokens.every(token=>haystacks.some(text=>{
      if(text.includes(token))return true;
      if(token.length<2)return false;
      let position=0;
      for(const ch of text){if(ch===token[position]&&++position===token.length)return true;}
      return false;
    }));
  }
  // Dependency captions are a legacy native representation. Keep saved values
  // in the store, but do not render controls that cannot currently apply.
  const dependencyPrefix=/^\[(?:需先|需开启|需选择|需要 |当前模式不|此功能暂不可用|当前控制实现不能|规则数据模式)[^\]]*\]\s*/;
  const dependencyHidden=c=>!c.runtimeError&&c.enabled===false&&(dependencyPrefix.test(c.label||c.text||'')||/^当前不可用：(?!硬件断点预算不足)/.test(c.hint||''));
  // Native feedback labels are not independent settings. Keep exceptional
  // feedback and real measurements, but do not repeat switch/choice values.
  const routineStatusIds=new Set([866,807,809,813,888,9093,9098,9190,9192,9194,9197,9223,9303,9406,9407,9460,9461,9464,9471,9491,9493,9495,9498,9499,9532,9537,9539,9540,9751]);
  function redundantStatus(c){
    if(c.type!=='label'||c.groupHeader||c.runtimeError||c.debug)return false;
    const value=(c.text||c.label||'').trim();
    if(/失败|异常|冲突(?!时)|错误|未就绪|未能|不支持|还原未完成|拒绝|受阻|预算不足/.test(value)&&!/无冲突/.test(value))return false;
    return routineStatusIds.has(c.nativeId)||Boolean(c.nativeId&&/^[^：:\n]{1,48}[：:]\s*(?:关闭|开启|已关闭|已开启|已启用|未启用|原实现|原版|暂不可用|已停用)(?:\s*[（(][^）)]*[）)])?$/.test(value));
  }
  function displaySettingLabel(c){
    const value=(c.label||(c.type==='label'?c.text:'')).replace(dependencyPrefix,'');
    if(c.type==='label'||!/^设置\s*\d+$/.test(value)&&value)return value;
    return ({hotkey:'快捷键',choice:'选项',number:'数值',range:'数值',text:'输入内容',button:'操作'})[c.type]||'设置';
  }
  function applicableSettings(items,allControls){
    const aircraft=allControls.find(c=>c.nativeId===9195||c.id===9195);
    const policy=aircraft?.selected;
    const quotaIds=new Set([710,711,712,713,714,715,716,717,718,751]);
    const damageIds=new Set([9794,9795]);
    return settingLines(items).flatMap(line=>{
      const ids=line.map(c=>c.nativeId||c.id),first=line[0];
      if(Number.isInteger(policy)&&policy>=0){
        if(policy!==0&&(ids.some(id=>quotaIds.has(id))||line.some(c=>c.type==='label'&&/^(?:\[[^\]]+\]\s*)?飞机分配攻击数量$/.test(c.label||c.text))))return [];
        if(policy!==1&&ids.some(id=>damageIds.has(id)))return [];
      }
      if(dependencyHidden(first))return [];
      const visible=line.filter(c=>!dependencyHidden(c));
      // A disabled legacy editor may share a label with its caption. Do not
      // leave that caption stranded if all of its editors were hidden.
      if(visible.length<line.length&&visible.every(c=>c.type==='label'))return [];
      return visible;
    });
  }
  function groupControls(controls, query = '') {
    const groups=new Map(),needle=query.trim().toLocaleLowerCase();let heading='常用设置';
    for(const original of controls) {
      let control=original;
      if(control.visible===false)continue;
      // Social bindings are one named, collapsed feature, not nine loose rows.
      if(control.type==='hotkey'&&control.nativeId>=870&&control.nativeId<=878&&control.group==='喝彩与嘲讽快捷键'){
        control={...control,featureId:9604,groupHeader:false,
          label:control.nativeId===870?'喝彩':'嘲讽 '+(control.nativeId-870)};
      }else if(control.group==='喝彩与嘲讽快捷键'&&control.type==='label')continue;
      if(control.type==='heading'){heading=control.label || control.text || heading;continue;}
      if(control.type==='label' && !control.label && !control.text)continue;
      const name=control.group || heading;
      if(!groups.has(name))groups.set(name,[]);groups.get(name).push(control);
    }
    for(const [name,items] of groups){const visible=applicableSettings(items,controls);if(visible.length)groups.set(name,visible);else groups.delete(name);}
    if(needle)for(const [name,items] of groups) {
      const matches=[];
      for(const block of featureBlocks(items)){
        const matchingLines=settingLines(block.controls).filter(line=>line.some(control=>
          fuzzyMatch(needle,[control.label,control.text,control.hint,name,control.section,...control.options,...control.optionDescriptions])
        ));
        if(!matchingLines.length)continue;
        // Named features can contain controls that depend on each other.
        // A search for a permission, a type ID, or an action keeps its whole card.
        if(block.title)matches.push(...block.controls);
        else matches.push(...block.headers,...matchingLines.flat());
      }
      const unique=[...new Map(matches.map(control=>[control.id,control])).values()];
      if(unique.length)groups.set(name,unique);else groups.delete(name);
    }
    return groups;
  }
  const isFeatureHeader=control=>control.groupHeader&&!['label','heading'].includes(control.type);
  const isExplanation=control=>control.type==='label'&&!control.groupHeader&&(!control.featureId||!control.nativeId);
  const hasFeatureConfig=block=>Boolean(block.title||block.headers.length)&&block.details.some(control=>!['label','heading'].includes(control.type));
  // Primary gestures belong to the feature, not to the old Win32 fold/row.
  // IDs are stable native presentation IDs; action tokens are never changed.
  // Multi-action features (aircraft allocation modes, zoom, pause/step, etc.)
  // intentionally retain their individual action bindings in the details.
  const PRIMARY_GESTURES=new Map([
    [458,[450,729]],[459,[451]],[477,[478,730]],[702,[703,704,732]],
    [719,[725,726,735]],[720,[727,728,737]],[721,[789,738]],
    [9400,[9440,9441]],[9401,[9442,9443]],[9402,[9444,9445]],
    [111,[211]],[100,[200]],[455,[456]],[899,[9502]],
    [804,[9506]],[880,[9508]],[885,[9507]],[9530,[9535]],[9496,[9505]],
    [470,[9504]],[9050,[9051]],[9541,[9542]],[9462,[9453]],[9094,[9095]]
  ]);
  const gestureChoice=c=>c.type==='choice'&&(
    c.options.includes('中键')&&c.options.includes('侧键 1')||
    c.options.includes('仅鼠标')&&c.options.includes('自定义'));
  function finishFeatureBlock(block){
    const master=block.headers.find(isFeatureHeader)||block.headers.find(c=>c.type==='toggle');
    const ids=master&&PRIMARY_GESTURES.get(master.nativeId);
    if(!ids)return block;
    const owned=block.controls.filter(c=>ids.includes(c.nativeId)&&(c.type==='hotkey'||gestureChoice(c)));
    if(!owned.some(c=>c.type==='hotkey'))return block;
    const tokens=new Set(owned.map(c=>c.id));
    // Compose the shortcut beside its master even when Win32 put it in a
    // different row. Keep keyboard, mouse and preset together for the existing
    // shared shortcut popup, and keep the native action ID and original data.
    const row=master.row>0?master.row:1;
    const rest=block.headers.filter(c=>c.id!==master.id&&!tokens.has(c.id));
    const headers=[{...master,row,column:master.column>0?master.column:1},
      ...owned.map((c,i)=>({...c,row,column:i+2})),...rest];
    return {...block,headers,details:block.details.filter(c=>!tokens.has(c.id))};
  }
  // Keep compound command rows intact and give each marked feature its own settings.
  function featureBlocks(controls) {
    if(controls.flatFeatureBlocks)return controls.flatFeatureBlocks;
    const lines=settingLines(controls);
    // Legacy panels sometimes supplied a self-named master switch plus
    // independent child rows but no GroupHeader / Feature metadata. Infer
    // ownership only for that unambiguous pattern; broad groups such as
    // "自动功能" with several switches must never swallow other features.
    const firstLine=lines[0]||[];
    const main=firstLine.find(control=>control.type==='toggle');
    const tail=lines.slice(1).flat();
    if(lines.length>1&&main&&main.group&&main.group===main.label&&
       controls.every(control=>control.group===main.group)&&
       !controls.some(control=>control.featureId||control.groupHeader)&&
       !tail.some(control=>control.layoutBreak||control.type==='toggle'||control.type==='heading')&&
       tail.some(control=>!['heading','label'].includes(control.type))){
      return [finishFeatureBlock({key:'inferred:'+main.id,title:main.group,headers:firstLine,
        details:tail,controls:[...firstLine,...tail]})];
    }
    const blocks=[],named=new Map();let current=null,common=[];
    const flush=()=>{
      if(current){blocks.push(current);current=null;}
      if(common.length){
        blocks.push({key:'common:'+common[0].id,headers:[],details:common,controls:common});
        common=[];
      }
    };
    for(const line of lines){
      const first=line[0];
      if(first.featureId){
        flush();
        let block=named.get(first.featureId);
        if(!block){
          block={key:'named:'+first.featureId,title:first.group,headers:[],details:[],controls:[]};
          named.set(first.featureId,block);blocks.push(block);
        }
        const primary=line.some(isFeatureHeader);
        const hasGesture=line.some(c=>c.type==='hotkey');
        for(const control of line){
          const manualTypeScaffold=control.featureId===9610&&
            (control.type==='label'&&control.nativeId===905||control.type==='button'&&control.nativeId===9610);
          if(manualTypeScaffold)continue;
          const companion=primary&&(control.type==='button'||control.type==='hotkey'||hasGesture&&gestureChoice(control));
          (isFeatureHeader(control)||companion?block.headers:block.details).push(control);
        }
        block.controls.push(...line);
        continue;
      }
      if(first.layoutBreak||line.some(control=>control.groupHeader&&control.type==='label'))flush();
      const header=line.find(isFeatureHeader);
      if(header){
        flush();current={key:'feature:'+header.id,headers:line,details:[],controls:[...line]};
      }else if(current){current.details.push(...line);current.controls.push(...line);}
      else common.push(...line);
    }
    flush();return blocks.map(finishFeatureBlock);
  }
  // Navigation pages are the only category level. Keep the original native
  // feature boundaries before flattening so parameter ownership survives.
  const FLAT_PAGE_NAMES=['鼠标','渲染','监控视图','键鼠与选兵','战术操作','进驻与装卸','自动功能','生产','游戏规则','实验功能',null];
  function layoutGroups(controls,query='',navigationIndex=0){
    const groups=groupControls(navigationIndex===10?controls:controls.filter(c=>!redundantStatus(c)),query);
    const pageName=FLAT_PAGE_NAMES[navigationIndex];
    if(!pageName||!groups.size)return groups;
    const flat=[],blocks=[];
    for(const [name,items] of groups){
      for(const block of featureBlocks(items)){
        const key=name+':'+block.key;
        blocks.push({...block,key});
        flat.push(...block.controls);
      }
    }
    flat.flatFeatureBlocks=blocks;
    return new Map([[pageName,flat]]);
  }
  const PRODUCTION_PAGE=7;
  function displayPageControls(controls,index){
    if(index<2)return controls.filter(control=>(control.group==='渲染')===(index===1));
    if(index===2)return controls;
    if(index===6||index===PRODUCTION_PAGE)
      return controls.filter(control=>(control.group==='生产预定')===(index===PRODUCTION_PAGE));
    return controls;
  }
  const pageCategory={3:1,4:2,5:3,6:4,7:4,8:5,9:6,10:7};
  const targetFor=index=>index<2?{module:0,category:0}:index===2?{module:1,category:0}:{module:2,category:pageCategory[index]??1};
  const restoredIndex=(category,section)=>category===0?(section===1?2:0):({1:3,2:4,3:5,4:6,5:8,6:9,7:10}[category]??0);
  // The adapter already exports the original logical row. Keep its related
  // editors together instead of turning every native widget into a full row.
  // Missing/default coordinates must never combine unrelated settings.
  function settingLines(controls) {
    const lines=[];
    for (const control of controls) {
      const previous=lines.at(-1), positioned=control.row>0 && control.column>0;
      if (control.type!=='toggle' && !control.layoutBreak && positioned && previous && previous[0].row===control.row &&
          previous[0].column>0 && previous[0].featureId===control.featureId) previous.push(control);
      else lines.push([control]);
    }
    return lines;
  }
  function inlineLabel(control, hasPreset=false) {
    if(control.type==='hotkey')return hasPreset?'自定义键':control.options.includes('hold')?'按住键':'快捷键';
    if(control.type==='choice') {
      if(control.options.includes('仅鼠标') && control.options.includes('自定义'))return '按键';
      if(control.options.includes('中键') && control.options.includes('侧键 1'))return '鼠标';
      return '选项';
    }
    return {number:'数值',range:'数值',text:'内容'}[control.type] || '';
  }
  global.RA2ConsoleCore = Object.freeze({ ConsoleStore, pageKey, canonical, fuzzyMatch, redundantStatus, displaySettingLabel, applicableSettings, groupControls, settingLines, featureBlocks, hasFeatureConfig, layoutGroups, displayPageControls, targetFor, restoredIndex, keyName, encodeHotkey, virtualKey, validText, placeAfter, canonicalDebug, debugAddress, debugStatus, debugKindLabel, debugToggleLabel, filterDebugControls, debugToolControls, DEBUG_STALE_MS, MODES });
  if (typeof document === 'undefined') return;

  const $ = id => document.getElementById(id);
  const CATEGORIES = [
    ['鼠标','管理鼠标外观、刷新率与位置。','<path d="M7 3v11m0 0 4-4m-4 4-4-4M14 5h6v14h-6z"></path>'],
    ['渲染','画面效果、GPU 加速与帧率。','<rect x="3" y="5" width="18" height="14" rx="2"></rect><path d="m7 14 4-4 3 3 3-4"></path>'],
    ['监控视图','副相机、小地图、生产提醒与战场信息。','<rect x="3" y="4" width="18" height="16" rx="2"></rect><path d="M7 10h10M9 15h6"></path>'],
    ['键鼠与选兵','快捷键、组合操作、选兵与编组。','<rect x="3" y="7" width="18" height="12" rx="3"></rect><path d="M7 11h2m-1-1v2m4-1h2m4-1v2"></path>'],
    ['战术操作','移动攻击、目标分配、巡逻与路径点。','<path d="M4 18 18 4m-8 0h8v8"></path><circle cx="6" cy="6" r="2"></circle>'],
    ['进驻与装卸','高级进驻、智能卸载与自动装车。','<path d="M3 12h18M13 4l8 8-8 8"></path><rect x="3" y="5" width="7" height="14" rx="1"></rect>'],
    ['自动功能','自动战斗、资源管理与辅助操作。','<path d="m13 2-8 12h6l-1 8 9-13h-6l1-7Z"></path>'],
    ['生产','生产预定、队列与面板设置。','<path d="M3 20V9l6 3V7l6 4V4h4l2 16H3Zm4-4h2m3 0h2m3 0h2"></path>'],
    ['游戏规则','游戏速度、科技、地图与操控权限。','<path d="M4 6h16M4 12h16M4 18h16"></path><circle cx="9" cy="6" r="2" fill="currentColor" stroke="none"></circle><circle cx="15" cy="12" r="2" fill="currentColor" stroke="none"></circle><circle cx="8" cy="18" r="2" fill="currentColor" stroke="none"></circle>'],
    ['实验功能','原生视图、剧情触发与兼容设置。','<path d="M9 3h6m-5 0v7l-6 9a1 1 0 0 0 1 2h14a1 1 0 0 0 1-2l-6-9V3M8 14h8"></path>'],
    ['调试','运行状态与平台兼容性。','<path d="M8 3v3m8-3v3M4 10H1m22 0h-3M4 16H1m22 0h-3M8 21v-3m8 3v-3"></path><rect x="4" y="6" width="16" height="12" rx="3"></rect>']
  ];
  const navigationButtons=new Map();
  let selectedCategory = 0, search = '', scheduled = false, renderedPage = '', toastTimer = null, capture = null, userNavigated = false, restoredNavigation = false;
  let hotkeyOptions = null;
  let debugGroup = '', debugFilter = '', debugGroupSignature = '';
  const debugRows = new Map();
  const groupNodes = new Map(), expandedFeatures = new Set(), searchFeatureFolds = new Map();
  const bridge = global.chrome?.webview;
  const store = new ConsoleStore(message => { if (bridge?.postMessage) bridge.postMessage(message); }, schedule);
  global.RA2Console = Object.freeze({ store, receive: message => store.receive(message) });
  function schedule() { if (scheduled) return; scheduled = true; requestAnimationFrame(() => { scheduled = false; render(); }); }
  function notify(text) { const element = $('toast'); element.textContent = text; element.hidden = false; clearTimeout(toastTimer); toastTimer = setTimeout(() => { element.hidden = true; }, 6000); }
  function setSearch(value) { if(search!==value){searchFeatureFolds.clear();closeHotkeyOptions();}search=value; }
  function navigate(index,restored=false){
    if(!Number.isInteger(index)||index<0||index>=CATEGORIES.length)return;
    if(!restored)userNavigated=true;
    selectedCategory=index;setSearch('');$('search').value='';closeHotkeyOptions();capture=null;
    const target=targetFor(index);
    if(restored){store.current=target;schedule();}
    else store.navigate(target.module,target.category,index);
    const content=$('contentScroll');
    content.scrollTop=0;
    content.scrollLeft=0;
  }
  const navGroups={0:'显示',3:'对局工具',8:'高级'};
  // Product-first ordering without changing the backend module/category IDs.
  const navOrder=[3,4,5,6,PRODUCTION_PAGE,0,1,2,8,9,10];
  for(const index of navOrder){
    if(navGroups[index]){const group=document.createElement('div');group.className='nav-group-label';group.textContent=navGroups[index];$('navigation').append(group);}
    const button=document.createElement('button');button.className='nav-button';button.type='button';button.dataset.pageIndex=String(index);
    button.innerHTML=`<svg viewBox="0 0 24 24" aria-hidden="true">${CATEGORIES[index][2]}</svg><span></span>`;
    button.querySelector('span').textContent=CATEGORIES[index][0];button.setAttribute('aria-label',CATEGORIES[index][0]);button.title=CATEGORIES[index][0];
    button.addEventListener('click',()=>navigate(index));$('navigation').append(button);navigationButtons.set(index,button);
  }
  $('search').setAttribute('aria-keyshortcuts','Control+f');
  $('search').addEventListener('input', event => { setSearch(event.target.value); schedule(); });
  $('search').addEventListener('keydown', event => { if (!composingKey(event) && event.key === 'Escape' && !capture) { event.preventDefault(); $('search').value = ''; setSearch(''); schedule(); } });
  $('clearSearch').addEventListener('click', () => { $('search').value = ''; setSearch(''); if(selectedCategory===10){debugGroup=debugFilter='';$('debugGroup').value=$('debugFilter').value='';} schedule(); $('search').focus(); });
  $('debugGroup').addEventListener('change',event=>{debugGroup=event.target.value;schedule();});
  $('debugFilter').addEventListener('change',event=>{debugFilter=event.target.value;schedule();});
  $('moduleToggle').addEventListener('change', event => store.enable(targetFor(selectedCategory).module, event.target.checked));
  $('retrySave').addEventListener('click', () => store.retryConfig());
  $('reconnect').addEventListener('click', event => {
    if (event.detail>1) return;
    store.reconnect();
  });
  $('reconnect').addEventListener('keydown', event => {
    if (event.repeat && (event.key==='Enter' || event.key===' ')) event.preventDefault();
  });
  function configurableFeatures() {
    if(selectedCategory===PRODUCTION_PAGE)return [];
    const features=[];
    for(const group of groupNodes.values())
      for(const block of featureBlocks(group.controls))
        if(hasFeatureConfig(block))features.push({group,key:block.key});
    return features;
  }
  $('foldAll').addEventListener('click',()=>{
    const features=configurableFeatures();
    const expand=!features.some(({group,key})=>featureExpanded(group,key));
    for(const {group,key}of features)setFeatureExpanded(group,key,expand);
    schedule();
  });
  document.addEventListener('keydown', event => { if (!capture && !composingKey(event) && event.ctrlKey && event.key.toLowerCase() === 'f') { event.preventDefault(); $('search').focus(); $('search').select(); } });
  const observer = typeof IntersectionObserver === 'function' ? new IntersectionObserver(entries => { for (const entry of entries) { const group = entry.target._group; if (!group) continue; group.intersecting = entry.isIntersecting; if (entry.isIntersecting) updateGroup(group); else if (!group.body.contains(document.activeElement)) unmountGroup(group); } }, { root: $('contentScroll'), rootMargin: '600px' }) : null;
  const estimateRows=controls=>44*settingLines(controls).length;
  const chunkObserver=typeof IntersectionObserver==='function'?new IntersectionObserver(entries=>{for(const entry of entries){const chunk=entry.target._chunk;if(!chunk)continue;chunk.intersecting=entry.isIntersecting;if(entry.isIntersecting)updateChunk(chunk);else unmountChunk(chunk);}},{root:$('contentScroll'),rootMargin:'500px'}):null;
  function clearGroups(){
    for(const group of groupNodes.values()){
      observer?.unobserve(group.section);
      for(const feature of group.features.values()){releaseFeatureChunks(feature.paramsChunks);releaseFeatureChunks(feature.hotkeysChunks);}
      group.section.remove();
    }
    groupNodes.clear();
  }
  // No second, old-style collapsible group. Only a feature's own configuration
  // can expand; a section heading is always a static, non-interactive heading.
  function featureFoldKey(group,key){return renderedPage+'/'+group.name+'/'+key;}
  function featureExpanded(group,key){const foldKey=featureFoldKey(group,key);return group.searching?!searchFeatureFolds.get(foldKey):expandedFeatures.has(foldKey);}
  function setFeatureExpanded(group,key,value){closeHotkeyOptions();const foldKey=featureFoldKey(group,key);if(group.searching)searchFeatureFolds.set(foldKey,!value);else if(value)expandedFeatures.add(foldKey);else expandedFeatures.delete(foldKey);}
  function updateNoteHelp(owner, name, notes, before=null) {
    const lines=notes.filter(note=>!note.runtimeError)
      .flatMap(note=>[isExplanation(note)?note.text||note.label:'',note.hint]).filter(Boolean);
    const text=[...new Set(lines)].join('\n');
    if(text&&!owner.noteHelp){
      const help=document.createElement('details'),summary=document.createElement('summary'),body=document.createElement('p');
      help.className='label-help';summary.className='info-summary';summary.textContent='ⓘ';
      body.className='label-help-text';help.append(summary,body);
      owner.insertBefore(help,before);owner.noteHelp={help,summary,body};
    }
    if(owner.noteHelp){
      const {help,summary,body}=owner.noteHelp;
      const caption='查看'+name+'的说明';
      help.hidden=!text;
      if(!text||summary.title!==caption)help.open=false;
      summary.title=caption;summary.setAttribute('aria-label',caption);
      if(body.textContent!==text)body.textContent=text;
    }
    return Boolean(text);
  }
  function makeGroup(name){
    const section=document.createElement('section'),summary=document.createElement('div'),title=document.createElement('h2'),body=document.createElement('div'),status=document.createElement('div');
    section.className='settings-group';summary.className='group-summary';title.className='group-title';title.textContent=name;
    summary.append(title);body.className='group-body';status.className='group-status';status.dataset.tone='error';
    status.hidden=true;status.setAttribute('role','alert');section.append(summary,body,status);
    const group={name,section,summary,body,status,controls:[],features:new Map(),intersecting:!observer};
    section._group=group;observer?.observe(section);return group;
  }
  function releaseFeatureChunks(state){
    if(!state)return;
    for(const chunk of state.items){chunkObserver?.unobserve(chunk.element);chunk.element.remove();}
    state.items=[];state.signature='';
  }
  function updateChunk(chunk){
    if(!chunk.intersecting&&chunkObserver&&!chunk.element.contains(document.activeElement)){unmountChunk(chunk);return;}
    chunk.element.style.minHeight='';updateRows(chunk.element,chunk.rows,chunk.controls,chunk.subsettings);
  }
  function unmountChunk(chunk){
    if(chunk.element.contains(document.activeElement))return;
    const measured=chunk.element.getBoundingClientRect().height;
    chunk.element.style.minHeight=(measured||estimateRows(chunk.controls))+'px';
    chunk.element.replaceChildren();chunk.rows.clear();
  }
  function updateFeatureRows(container,rowMap,controls,subsettings,chunkState){
    if(controls.length>48&&chunkObserver){
      const lines=settingLines(controls),batches=[];let batch=[],size=0;
      for(const line of lines){if(size&&size+line.length>24){batches.push(batch);batch=[];size=0;}batch.push(...line);size+=line.length;}
      if(batch.length)batches.push(batch);
      const signature=controls.map(control=>control.id+':'+control.row+':'+control.column).join(',');
      if(chunkState.signature!==signature){
        releaseFeatureChunks(chunkState);container.replaceChildren();rowMap.clear();chunkState.signature=signature;
        for(const controlsInChunk of batches){
          const element=document.createElement('div'),chunk={element,controls:controlsInChunk,rows:new Map(),subsettings,intersecting:false};
          element.className='rows-chunk';element.style.minHeight=estimateRows(controlsInChunk)+'px';element._chunk=chunk;
          chunkState.items.push(chunk);container.append(element);chunkObserver.observe(element);
        }
      }
      chunkState.items.forEach((chunk,index)=>{chunk.controls=batches[index]||[];chunk.subsettings=subsettings;updateChunk(chunk);});
      return;
    }
    if(chunkState.items.length)releaseFeatureChunks(chunkState);
    updateRows(container,rowMap,controls,subsettings);
  }
  function unmountGroup(group){
    if(group.body.contains(document.activeElement))return;
    const measured=group.body.getBoundingClientRect().height;
    group.body.style.minHeight=(measured||40*group.controls.length)+'px';
    for(const feature of group.features.values()){
      releaseFeatureChunks(feature.paramsChunks);releaseFeatureChunks(feature.hotkeysChunks);
      feature.element.remove();
    }
    group.features.clear();group.body.replaceChildren();
  }
  function makeFeatureSection(titleText,className){
    const section=document.createElement('section'),title=document.createElement('div'),rows=document.createElement('div');
    section.className=className;title.className='feature-subheading';title.textContent=titleText;rows.className='feature-rows';section.append(title,rows);
    return {section,title,rows,controls:new Map()};
  }
  function updateFeatureCards(group,blocks){
    const wanted=new Set();let after=null;
    for(const block of blocks){
      const key=block.key,hasHeader=Boolean(block.title||block.headers.length);
      wanted.add(key);let feature=group.features.get(key);
      if(!feature){
        const element=document.createElement('section'),header=document.createElement('div'),main=document.createElement('div'),button=document.createElement('button'),details=document.createElement('div');
        element.className=hasHeader?'feature-card':'feature-common';
        header.className='feature-header';main.className='feature-main-control';button.className='feature-config-toggle';button.type='button';
        const caption=document.createElement('h3');caption.className='feature-title';
        const activeScopes=document.createElement('span');activeScopes.className='feature-scope-state';activeScopes.hidden=true;
        caption.append(activeScopes);
        const actions=document.createElement('div');actions.className='feature-header-actions';actions.append(button);
        details.className='feature-details';header.append(main,actions);if(hasHeader)element.append(header);element.append(details);
        const params=makeFeatureSection('参数','feature-config'),hotkeys=makeFeatureSection('快捷键','feature-hotkeys');
        details.append(params.section,hotkeys.section);
        feature={key,element,header,main,caption,activeScopes,actions,button,details,mainRows:new Map(),params,hotkeys,paramsChunks:{items:[],signature:''},hotkeysChunks:{items:[],signature:''}};
        group.features.set(key,feature);
        if(hasHeader)button.addEventListener('click',()=>{
          setFeatureExpanded(group,key,!featureExpanded(group,key));
          updateGroup(group);updateFoldAction();
        });
      }
      if(block.headers.length)updateRows(feature.main,feature.mainRows,block.headers.filter(control=>!isExplanation(control)));
      else if(hasHeader){
        if(feature.caption.parentNode!==feature.main){
          feature.caption.prepend(document.createTextNode(block.title));
          feature.main.append(feature.caption);
        }
        const scopes=['适用单位清单','命令类型手动指定'].includes(block.title)?block.controls.filter(c=>c.type==='toggle'&&store.value(c,'toggle')).length:0;
        feature.activeScopes.hidden=!scopes;
        feature.activeScopes.textContent=scopes===1?'已限定范围':scopes>1?`${scopes} 项限制已启用`:'';
      }
      const master=feature.mainRows.get(block.headers.find(control=>control.type==='toggle')?.id);
      const actionParent=master?.element||feature.header;
      if(feature.actions.parentNode!==actionParent)actionParent.insertBefore(feature.actions,master?.editor||null);
      const hasConfig=hasFeatureConfig(block);
      const compactProduction=selectedCategory===PRODUCTION_PAGE;
      const expanded=compactProduction||!hasConfig||featureExpanded(group,key);
      feature.button.hidden=!hasConfig||compactProduction;
      if(hasHeader){
        const head=block.headers.find(isFeatureHeader);
        const label=block.title||head?.label||head?.text||'功能';
        const hasNote=updateNoteHelp(feature.actions,label,block.controls.filter(control=>control.type==='label'&&!control.groupHeader),feature.button);
        feature.actions.hidden=compactProduction||(!hasConfig&&!hasNote);
        feature.button.textContent=expanded?'收起':'展开';
        feature.button.setAttribute('aria-expanded',String(expanded));
        feature.button.setAttribute('aria-label',(expanded?'收起 ':'展开 ')+label+' 的设置');
        feature.button.title=(expanded?'收起 ':'展开 ')+label+' 的设置';
      }
      const settings=block.details.filter(control=>!isExplanation(control));
      const lines=settingLines(settings);
      const hotkeys=hasHeader?lines.filter(line=>line.every(c=>c.type==='hotkey')).flat():[];
      const hotkeyIds=new Set(hotkeys.map(c=>c.id));
      const params=settings.filter(c=>!hotkeyIds.has(c.id));
      feature.params.section.hidden=!params.length;feature.hotkeys.section.hidden=!hotkeys.length;
      // The fold already establishes the hierarchy. Do not repeat oversized
      // "参数 / 快捷键" subheadings for every individual feature.
      feature.params.title.hidden=true;
      feature.hotkeys.title.hidden=true;
      feature.details.hidden=!expanded||!settings.length;
      feature.element.classList.toggle('is-expanded',expanded&&hasConfig);
      feature.element.classList.toggle('has-settings',hasConfig);
      // Render only mounted details. Avoid work on hundreds of collapsed cards.
      if(expanded){
        updateFeatureRows(feature.params.rows,feature.params.controls,params,hasHeader,feature.paramsChunks);
        updateFeatureRows(feature.hotkeys.rows,feature.hotkeys.controls,hotkeys,true,feature.hotkeysChunks);
      }
      placeAfter(group.body,feature.element,after);after=feature.element;
    }
    for(const [key,feature]of group.features)if(!wanted.has(key)){
      releaseFeatureChunks(feature.paramsChunks);releaseFeatureChunks(feature.hotkeysChunks);
      feature.element.remove();group.features.delete(key);
    }
  }
  function updateRows(container,rows,controls,subsettings=false) {
    const ids=new Set(controls.map(control=>control.id));
    for(const [id,row] of rows)if(!ids.has(id)){row.element.remove();rows.delete(id);}
    const lines=container._settingLines || (container._settingLines=new Map()), wanted=new Set();let after=null;
    for(const members of settingLines(controls)) {
      const first=members[0],key=first.id;
      wanted.add(key);let line=lines.get(key);
      if(!line){line=document.createElement('div');line.className='settings-line';lines.set(key,line);}
      const compound=members.length>1,name=first.label || first.text;
      const commandRow=first.type==='button'&&(!subsettings||members.slice(1).some(c=>c.type==='hotkey'));
      line.classList.toggle('action-command-row',commandRow);
      line.classList.toggle('keyboard-setting-row',members.some(c=>c.type==='hotkey'));
      line.classList.toggle('compound-row',compound);line.classList.toggle('subsettings-line',subsettings);
      const hasPreset=members.some(control=>control.type==='choice' && control.options.includes('仅鼠标') && control.options.includes('自定义'));
      let previous=null,parent=line;
      const hotkeyControl=members.find(c=>c.type==='hotkey');
      const mouseControl=hotkeyControl&&members.find(c=>c.type==='choice'&&c.options.includes('中键')&&c.options.includes('侧键 1'));
      const presetControl=hotkeyControl&&members.find(c=>c.type==='choice'&&c.options.includes('仅鼠标')&&c.options.includes('自定义'));
      for(const [index,control] of members.entries()) {
        let row=rows.get(control.id);
        if(!row || row.type!==control.type || row.presentation!==control.presentation || Boolean(row.textInput)!==(control.type==='choice' && !control.readonly && control.presentation!=='list')) {
          const next=makeRow(control);if(row)row.element.replaceWith(next.element);row=next;rows.set(control.id,row);
        }
        row.control=control;
        if(control===hotkeyControl)row.pairedMouse=mouseControl||null;
        row.commandAction=commandRow&&index===0&&Boolean(hotkeyControl);
        // An unowned choice, number or hotkey is a full feature row, not
        // a subordinate field simply because it is not a switch.
        row.element.dataset.settingLevel=control.type==='label'?'status':subsettings || (compound && index>0)?'secondary':'primary';
        row.inlineLabel=compound && index>0 && control.label===name?inlineLabel(control,hasPreset):null;
        // A pushbutton already carries its action name. Do not print it twice.
        if(control.type==='button' && control.label===control.text&&!row.commandAction)row.inlineLabel='';
        if(compound&&index>0&&control.type==='hotkey')row.inlineLabel='';
        row.element.classList.toggle('inline-hotkey',control.type==='hotkey'&&Boolean(row.inlineLabel));
        patchRow(row);
        if(control===presetControl){row.element.hidden=true;row.element.remove();continue;}
        if(control===mouseControl){row.inlineLabel='鼠标';patchRow(row);continue;}
        placeAfter(parent,row.element,previous);
        if(index===0&&row.companions){parent=row.companions;previous=null;}
        else previous=row.element;
      }
      if(hotkeyControl){const hotkeyRow=rows.get(hotkeyControl.id);if(hotkeyRow){const mouseRow=mouseControl&&rows.get(mouseControl.id);if(mouseRow){if(mouseRow.element.parentNode!==hotkeyRow.mouseSlot)hotkeyRow.mouseSlot.replaceChildren(mouseRow.element);}else hotkeyRow.mouseSlot.replaceChildren();hotkeyRow.mouseSlot.hidden=!mouseRow;}}
      placeAfter(container,line,after);after=line;
    }
    for(const [key,line] of lines)if(!wanted.has(key)){line.remove();lines.delete(key);}
  }
  function updateGroup(group){
    const blocks=featureBlocks(group.controls);
    const hasError=group.controls.some(control=>control.runtimeError||store.error(control.id));
    group.section.classList.toggle('has-runtime-error',hasError);
    const single=blocks.length===1&&(blocks[0].title===group.name||
      blocks[0].headers.some(control=>isFeatureHeader(control)&&(control.label||control.text)===group.name));
    const commonNotes=blocks.flatMap(block=>block.title||block.headers.length?[]:block.details.filter(isExplanation));
    const isPageGroup=group.name===CATEGORIES[selectedCategory][0];
    const hasNote=updateNoteHelp(isPageGroup?$('pageTitleBar'):group.summary,group.name,commonNotes);
    group.summary.hidden=isPageGroup||(!hasNote&&(!group.name||single));
    group.body.hidden=blocks.every(block=>!block.title&&block.controls.every(isExplanation));
    const errors=hasError?group.controls.flatMap(control=>{
      const error=store.error(control.id),label=control.label||control.text||'设置';
      if(error)return [label+'：'+error];
      if(!control.runtimeError)return [];
      return [control.type==='label'?label:label+(control.text&&control.text!==label?'：'+control.text:'：运行异常')];
    }):[];
    const statusText=[...new Set(errors)].join('\n');
    if(group.status.textContent!==statusText)group.status.textContent=statusText;
    group.status.hidden=!hasError;
    if(!group.intersecting&&observer&&!group.body.contains(document.activeElement)){unmountGroup(group);return;}
    group.body.style.minHeight='';
    updateFeatureCards(group,blocks);
  }
  function updateFoldAction(){
    const features=configurableFeatures();
    const expanded=features.some(({group,key})=>featureExpanded(group,key));
    $('foldAll').hidden=!features.length;
    $('foldAll').textContent=expanded?'全部收起':'全部展开';
  }
  function makeRow(control) {
    const element = document.createElement('div'), copy = document.createElement('div'), label = document.createElement('label'), description = document.createElement('p'), editor = document.createElement('div'); element.className = 'setting-row'; copy.className = 'setting-copy'; label.className = 'setting-label'; description.className = 'setting-description'; editor.className = 'setting-editor'; copy.append(label,description); element.append(copy,editor);
    element.dataset.type=control.type;
    const row = { element, copy, label, description, editor, control, type: control.type, presentation: control.presentation, input: null };
    const send = (action,value) => { if (!store.act(row.control.id,action,value)) notify('此操作目前不可用，请等待设置同步。'); };
    if (control.type === 'toggle') {
      const toggle=document.createElement('label'),input=document.createElement('input'),track=document.createElement('span'),state=document.createElement('span');
      const companions=document.createElement('div');
      companions.className='switch-companions';element.insertBefore(companions,editor);
      toggle.className='toggle';input.type='checkbox';input.setAttribute('role','switch');
      track.className='switch-track';track.setAttribute('aria-hidden','true');
      state.className='toggle-state';state.setAttribute('aria-hidden','true');
      input.addEventListener('change',event=>send('toggle',event.target.checked));
      toggle.append(input,state,track);editor.append(toggle);
      row.input=input;row.toggleState=state;row.companions=companions;
    }
    else if (control.type === 'button') { const button = document.createElement('button'); button.className = 'setting-button'; button.type = 'button'; button.addEventListener('click',event => {if(row.control.immediate&&event.detail>1)return;send('press');}); button.addEventListener('keydown',event=>{if(row.control.immediate&&event.repeat&&['Enter',' '].includes(event.key)){event.preventDefault();event.stopPropagation();}}); editor.append(button); row.input = button; }
    else if (control.type === 'choice') {
      const select = document.createElement('select'); select.addEventListener('change',event => { if (Number(event.target.value) >= 0) send('select',Number(event.target.value)); patchChoiceHelp(row,Number(store.value(row.control,'select'))); });
      if (control.presentation === 'list') { select.className = 'list-field'; select.size = 5; select.addEventListener('dblclick',() => { if (select.selectedIndex >= 0) send('activate',select.selectedIndex); }); select.addEventListener('keydown',event => { if (event.key === 'Enter' && select.selectedIndex >= 0) { event.preventDefault(); send('activate',select.selectedIndex); } }); }
      editor.append(select); row.input = select;
      const help=document.createElement('details'), summary=document.createElement('summary'), intro=document.createElement('p'), entries=document.createElement('div');
      help.className='choice-help';help.open=false;summary.className='info-summary';summary.textContent='ⓘ';summary.title='查看模式说明';summary.setAttribute('aria-label','查看模式说明');intro.className='choice-help-hint';entries.className='choice-help-entries';help.append(summary,intro,entries);editor.append(help);
      help.id=`choice-help-${store.current.module}-${control.id}`;row.choiceHelp=help;row.choiceSummary=summary;row.choiceIntro=intro;row.choiceEntries=entries;
      if (!control.readonly && control.presentation !== 'list') { const input = document.createElement('input'); input.className = 'field choice-text'; input.type = 'text'; input.setAttribute('aria-label',`${control.label}（自定义值）`); bindText(row,input); editor.prepend(input); row.textInput = input; select.style.minWidth = '55px'; select.style.maxWidth = '85px'; }
    }
    else if (control.type === 'text' || control.type === 'number') { const input = document.createElement('input'); input.className = 'field'; input.type = control.type === 'number' ? 'number' : 'text'; bindText(row,input); editor.append(input); row.input = input; }
    else if (control.type === 'range') { editor.classList.add('range-editor'); const input = document.createElement('input'), output = document.createElement('output'); input.type = 'range'; output.className = 'range-value'; input.addEventListener('input',event => { store.draft(row.control.id,Number(event.target.value)); output.textContent = event.target.value; }); input.addEventListener('change',event => { store.drafts.delete(controlKey(store.current.module,row.control.id)); send('range',Number(event.target.value)); }); editor.append(input,output); row.input = input; row.output = output; }
    else if (control.type === 'hotkey') makeHotkeyEditor(row,send);
    else if(control.type==='label'){ element.classList.add('label-row'); editor.remove(); }
    const inputId = `control-${store.current.module}-${control.id}`; if (row.input) { row.input.id = inputId; label.htmlFor = inputId; } return row;
  }
  function bindText(row,input) { input.autocomplete = 'off'; input.spellcheck = false; input.addEventListener('focus',() => { store.beginEdit(row.control.id); store.draft(row.control.id,input.value); }); input.addEventListener('input',() => store.draft(row.control.id,input.value)); input.addEventListener('blur',() => store.commit(row.control.id)); input.addEventListener('keydown',event => { if (composingKey(event)) return; if (event.key === 'Enter') { event.preventDefault(); store.commit(row.control.id); input.blur(); } else if (event.key === 'Escape') { event.preventDefault(); store.cancelEdit(row.control.id); input.blur(); } }); }
  function closeHotkeyOptions(restoreFocus=false) {
    const row=hotkeyOptions;
    if(!row)return;
    hotkeyOptions=null;if(capture?.row===row)stopCapture();row.hotkeyDetails.open=false;
    if(restoreFocus)row.hotkeySummary.focus();
  }
  function makeHotkeyEditor(row,send) {
    const {editor}=row;
    editor.classList.add('hotkey-editor');
    const button=document.createElement('button'),details=document.createElement('details');
    const summary=document.createElement('summary'),menu=document.createElement('div');
    const modeLabel=document.createElement('label'),mode=document.createElement('select');
    const doubleLabel=document.createElement('label'),check=document.createElement('input');
    const keyboardLabel=document.createElement('label'),mouseSlot=document.createElement('div');
    const specialLabel=document.createElement('label'),special=document.createElement('select');
    keyboardLabel.className='hotkey-keyboard';keyboardLabel.append(document.createTextNode('键盘'),button);
    mouseSlot.className='hotkey-mouse-slot';
    const clear=document.createElement('button');
    button.type='button';button.className='hotkey-capture';
    button.addEventListener('click',()=>{if(capture?.row===row)stopCapture();else startCapture(row);});
    details.className='hotkey-options';menu.className='hotkey-menu';
    summary.addEventListener('click',event=>{
      event.preventDefault();
      const wasOpen=details.open;
      closeHotkeyOptions();
      if(!wasOpen){details.open=true;hotkeyOptions=row;menu.scrollIntoView?.({block:'nearest',inline:'nearest'});}
    });
    const current=()=>Number(store.value(row.control,'hotkey'));
    mode.setAttribute('aria-label','触发方式');
    modeLabel.append(document.createTextNode('触发方式'),mode);
    mode.addEventListener('change',()=>send('hotkey',(current()&~0x3000)|Number(mode.value)));
    check.type='checkbox';doubleLabel.className='hotkey-double';
    doubleLabel.append(check,document.createTextNode('双击触发'));
    check.addEventListener('change',()=>send('hotkey',(current()&~0x8000)|(check.checked?0x8000:0)));
    special.setAttribute('aria-label','鼠标绑定');
    specialLabel.append(document.createTextNode('鼠标'),special);
    special.addEventListener('change',()=>{
      const vk=Number(special.value);
      if(vk){send('hotkey',(current()&0xb700)|vk);}
      special.value='0';
    });
    clear.type='button';clear.className='text-button hotkey-clear';clear.textContent='清除绑定';
    clear.setAttribute('aria-label','清除快捷键');
    clear.addEventListener('click',()=>{send('hotkey',0);closeHotkeyOptions(true);});
    menu.append(keyboardLabel,mouseSlot,specialLabel,modeLabel,doubleLabel,clear);details.append(summary,menu);editor.append(details);
    Object.assign(row,{input:button,mode,modeLabel,double:check,doubleLabel,clear,special,specialLabel,mouseSlot,hotkeyDetails:details,hotkeySummary:summary});
  }
  function patchChoiceHelp(row) {
    const c=row.control, descriptions=c.optionDescriptions || [];
    const available=descriptions.length===c.options.length && descriptions.some(Boolean);
    row.choiceHelp.hidden=!available;row.element.classList.toggle('has-choice-help',available);
    if(!available)return;
    const hint=String(c.hint||'');
    row.choiceIntro.textContent=hint;row.choiceIntro.hidden=!hint;
    const signature=JSON.stringify([c.options,descriptions,c.optionEnabled]);
    if(row.helpSignature!==signature){row.helpSignature=signature;row.choiceEntries.replaceChildren(...c.options.map((label,i)=>{const item=document.createElement('section'),title=document.createElement('strong'),text=document.createElement('p');title.textContent=label+(c.optionEnabled[i]===false?'（当前不可用）':'');text.textContent=descriptions[i]||'此选项暂无额外说明。';item.append(title,text);return item;}));}
  }
  function patchRow(row) {
    const control = row.control, error = store.error(control.id); row.element.dataset.pending = String(store.isPending(control.id)); row.element.classList.toggle('is-disabled',!control.enabled); row.element.classList.toggle('has-error',Boolean(error)||control.runtimeError);
    let labelText=(row.inlineLabel ?? displaySettingLabel(control)).replace(dependencyPrefix,''); const hintText=error || (control.runtimeError&&control.type!=='label'?(control.text||control.label):''); if(row.commandAction)labelText=control.text||control.label||'操作'; else if(control.type==='button' && labelText===(control.text || control.label || '执行'))labelText=''; if(!control.enabled)labelText=labelText.replace(/^\[此功能暂不可用\]\s*/,''); if(row.label.textContent!==labelText) row.label.textContent=labelText;row.label.hidden=!labelText; if(row.description.textContent!==hintText) row.description.textContent=hintText; row.description.hidden = !row.description.textContent;row.copy.hidden=!labelText&&!hintText;
    const optionHelp=control.type==='choice'&&(control.optionDescriptions||[]).some(Boolean);
    row.element.title=control.type==='label'||optionHelp?'':(!control.enabled&&/^\[此功能暂不可用\]/.test(control.label)?['此功能暂不可用',control.hint].filter(Boolean).join('\n'):control.hint);
    if(control.type==='label'){
      row.description.hidden=true;
      row.label.hidden=!labelText;row.copy.hidden=!labelText;row.element.hidden=!labelText;
      return;
    }
    row.element.hidden=false;
    if (!row.input) return;
    const disabled = !control.enabled || store.closed || store.state?.generation!==store.generation.get(store.current.module);
    row.element.classList.toggle('is-disabled',disabled);
    row.input.disabled = disabled; row.input.setAttribute('aria-label',row.inlineLabel?`${control.label} · ${row.inlineLabel}`:control.label || control.text || '设置');
    if (control.type === 'toggle') { row.input.checked = Boolean(store.value(control,'toggle'));row.toggleState.textContent=row.input.checked?'已开启':'已关闭'; }
    else if (control.type === 'button') { row.input.textContent = control.text || control.label || '操作'; row.input.hidden=row.commandAction; row.input.style.display=row.commandAction?'none':''; row.input.disabled = disabled || store.isPending(control.id); row.input.className=`setting-button action-${control.actionRole}`; }
    else if (control.type === 'choice') { const optionSignature = JSON.stringify([control.options,control.optionEnabled,control.optionDescriptions]); if (row.optionSignature !== optionSignature) { row.optionSignature = optionSignature; row.input.replaceChildren(...control.options.map((text,index) => { const option = document.createElement('option'); option.value = String(index); option.textContent = text; option.title = control.optionDescriptions[index] || ''; option.disabled = control.optionEnabled[index] === false; return option; })); } const index = Number(store.value(control,'select')); if (row.input.selectedIndex !== index) row.input.selectedIndex = index; patchChoiceHelp(row,index); if (row.textInput) { row.textInput.disabled = disabled; if (document.activeElement !== row.textInput) row.textInput.value = String(store.value(control,'text')); } }
    else if (control.type === 'text' || control.type === 'number') { row.input.readOnly = control.readonly; if (document.activeElement !== row.input || control.readonly) row.input.value = String(store.value(control,'text')); }
    else if (control.type === 'range') { row.input.min = control.min; row.input.max = control.max; row.input.step = control.step; const value = store.value(control,'range'); if (document.activeElement !== row.input) row.input.value = value; row.output.textContent = String(value); }
    else if (control.type === 'hotkey') {
      const value = Math.max(0, Number(store.value(control,'hotkey')) || 0);
      const bound = Boolean(value & 255);
      const modes = control.options.filter(option => ['press','release','hold'].includes(option));
      const allowed = modes.length ? modes : ['press','release','hold'];
      const signature = allowed.join(',');
      if (signature !== row.modeSignature) {
        row.modeSignature = signature;
        row.mode.replaceChildren(...allowed.map(name => {
          const option = document.createElement('option');
          option.value = String(MODES[name]);
          option.textContent = {press:'按下触发',release:'松开触发',hold:'持续按住'}[name];
          return option;
        }));
      }
      row.modeLabel.hidden = row.mode.hidden = !bound || allowed.length === 1;
      row.doubleLabel.hidden = row.clear.hidden = !bound;
      const keyboardOnly = control.options.includes('keyboardOnly');
      if (row.keyboardOnly !== keyboardOnly) {
        row.keyboardOnly = keyboardOnly;
        const keys = [['未绑定',0]];
        if (!keyboardOnly) keys.push(['鼠标左键',1],['鼠标右键',2],['鼠标中键',4],['鼠标侧键 1',5],['鼠标侧键 2',6]);
        row.special.replaceChildren(...keys.map(([text,vk]) => {
          const option = document.createElement('option');
          option.textContent = text;
          option.value = String(vk);
          return option;
        }));
      }
      const mode = value & 0x3000 || (allowed.length === 1 && allowed.includes("hold") ? MODES.hold : MODES.press);
      row.mode.value = String(mode);
      row.double.checked = Boolean(value & 0x8000);
      row.mode.disabled = row.double.disabled = row.clear.disabled = disabled || !bound;
      row.special.disabled = disabled;
      row.specialLabel.hidden=keyboardOnly||Boolean(row.pairedMouse);
      const binding=keyName(value);
      const mouse=row.pairedMouse;
      const buttonName=mouse?.options[Number(store.value(mouse,'select'))] || '';
      const keyLabel=bound?(value & 0x8000 ? '双击 '+binding : binding):'';
      const shortcut=buttonName==='停用'?'已停用':[keyLabel,buttonName].filter(Boolean).join(' + ')||'未设置';
      row.hotkeySummary.textContent=shortcut;
      row.hotkeySummary.dataset.bound=String(shortcut!=='未设置'&&shortcut!=='已停用');
      row.input.dataset.bound=String(bound);
      row.input.title=binding;
      row.input.textContent=capture?.row===row?'请按键…':binding;
      row.hotkeySummary.setAttribute('aria-label',[control.label,shortcut,'编辑快捷键'].filter(Boolean).join(' · '));
      row.hotkeySummary.title=shortcut+' · 编辑快捷键';
      row.hotkeyDetails.hidden=disabled;
      if(disabled&&hotkeyOptions===row)closeHotkeyOptions();
      row.input.classList.toggle('capturing',capture?.row === row);
    }
  }
  function startCapture(row) { stopCapture(); capture = { row, modifier: null, usedModifier: false }; row.input.focus(); patchRow(row); }
  function stopCapture() { const previous = capture?.row; capture = null; if (previous) patchRow(previous); }
  document.addEventListener('keydown',event => { if (!capture || composingKey(event)) return; event.preventDefault(); event.stopPropagation(); if (event.repeat) return; if (event.metaKey) { notify('当前快捷键格式不支持 Win 组合键，请使用 Ctrl、Shift 或 Alt。'); return; } if (['Shift','Control','Alt'].includes(event.key)) { capture.modifier = event; return; } capture.usedModifier = true; const row = capture.row, previous = Number(store.value(row.control,'hotkey')) || 0, value = encodeHotkey(event,previous); if (value !== null) { stopCapture(); store.act(row.control.id,'hotkey',value); } },true);
  document.addEventListener('keyup',event => { if (!capture || composingKey(event) || capture.usedModifier || !capture.modifier || event.key !== capture.modifier.key) return; event.preventDefault(); const row = capture.row, value = encodeHotkey(capture.modifier,Number(store.value(row.control,'hotkey')) || 0); if (value !== null) { stopCapture(); store.act(row.control.id,'hotkey',value); } },true);
  document.addEventListener('pointerdown',event => {
    if(capture&&event.target!==capture.row.input)stopCapture();
    if(hotkeyOptions&&!hotkeyOptions.hotkeyDetails.contains(event.target))closeHotkeyOptions();
  },true);
  document.addEventListener('keydown',event=>{
    if(capture||!hotkeyOptions||composingKey(event)||event.key!=='Escape'||event.defaultPrevented)return;
    event.preventDefault();event.stopPropagation();closeHotkeyOptions(true);
  },true);
  document.addEventListener('focusin',event => { if (capture && event.target !== capture.row.input) stopCapture(); });
  global.addEventListener('blur',stopCapture);
  function makeDebugRow() {
    const element=document.createElement('div'),entry=document.createElement('div'),purposeCell=document.createElement('div'),stateCell=document.createElement('div'),toggleCell=document.createElement('div');
    element.className='debug-row';element.setAttribute('role','row');
    for(const cell of [entry,purposeCell,stateCell,toggleCell])cell.setAttribute('role','cell');
    purposeCell.className='debug-purpose-cell';stateCell.className='debug-state-cell';toggleCell.className='debug-toggle-cell';
    const label=document.createElement('strong'),address=document.createElement('code'),meta=document.createElement('p'),purpose=document.createElement('p'),features=document.createElement('p');
    label.className='debug-entry-name';address.className='debug-address';meta.className='debug-entry-meta';purpose.className='debug-purpose';features.className='debug-features';
    entry.append(label,address,meta);purposeCell.append(purpose,features);
    const badges=document.createElement('div'),status=document.createElement('span'),hook=document.createElement('span'),detail=document.createElement('p'),age=document.createElement('p');
    badges.className='debug-badges';status.className=hook.className='debug-badge';detail.className='debug-detail';age.className='debug-age';badges.append(status,hook);stateCell.append(badges,detail,age);
    const caption=document.createElement('span'),toggle=document.createElement('label'),input=document.createElement('input'),track=document.createElement('span'),toggleState=document.createElement('p'),error=document.createElement('p');
    caption.className='debug-toggle-caption';caption.textContent='校验签名';toggle.className='toggle';input.type='checkbox';input.setAttribute('role','switch');track.className='switch-track';track.setAttribute('aria-hidden','true');toggle.append(input,track);
    toggleState.className='debug-toggle-state';error.className='debug-action-error';error.setAttribute('role','alert');toggleCell.append(caption,toggle,toggleState,error);element.append(entry,purposeCell,stateCell,toggleCell);
    const row={element,label,address,meta,purpose,features,status,hook,detail,age,input,toggleState,error,control:null};
    input.addEventListener('change',()=>{if(row.control)store.act(row.control.id,'toggle',input.checked);schedule();});
    return row;
  }
  function renderSettingsGroups(controls,query='') {
    const groups=layoutGroups(controls,query,selectedCategory);
    const pageName=CATEGORIES[selectedCategory][0];
    if(!groups.has(pageName))updateNoteHelp($('pageTitleBar'),pageName,[]);
    for(const [name,group]of groupNodes)if(!groups.has(name)){observer?.unobserve(group.section);for(const feature of group.features.values()){releaseFeatureChunks(feature.paramsChunks);releaseFeatureChunks(feature.hotkeysChunks);}group.section.remove();groupNodes.delete(name);}
    let after=null;for(const [name,items]of groups){let group=groupNodes.get(name);if(!group){group=makeGroup(name);groupNodes.set(name,group);}group.controls=items;group.searching=Boolean(query.trim());placeAfter($('settings'),group.section,after);after=group.section;updateGroup(group);}
    return groups.size>0;
  }
  function renderDebug(state) {
    // Diagnostics actions are ordinary adapter-issued controls. Keep them
    // reachable even when the catalogue search/filter has no matching entry.
    const tools=debugToolControls(state.controls);renderSettingsGroups(tools);$('settings').hidden=!tools.length;
    const now=Date.now(),current=state.generation===store.generation.get(state.module),all=state.controls.filter(control=>control.visible && control.debug?.present);
    const groups=[...new Set(all.map(control=>control.group || '未分组'))],signature=JSON.stringify(groups);
    if(debugGroupSignature!==signature){debugGroupSignature=signature;$('debugGroup').replaceChildren(...['',...groups].map(name=>{const option=document.createElement('option');option.value=name;option.textContent=name || '全部分组';return option;}));if(!groups.includes(debugGroup))debugGroup='';$('debugGroup').value=debugGroup;}
    const controls=filterDebugControls(all,{search,group:debugGroup,state:debugFilter,receivedAt:state.receivedAt,now,current}),visible=new Set(controls.map(control=>control.id));
    for(const [id,row] of debugRows)if(!visible.has(id)){row.element.remove();debugRows.delete(id);}
    let after=null;
    for(const control of controls){
      let row=debugRows.get(control.id);if(!row){row=makeDebugRow();debugRows.set(control.id,row);}row.control=control;row.element.dataset.controlId=String(control.id);row.element.dataset.siteId=String(control.debug.siteId);
      const d=control.debug,status=debugStatus(control,state.receivedAt,now,current),pending=store.isPending(control.id),error=store.error(control.id);
      row.label.textContent=control.label || `入口 ${d.siteId}`;row.address.textContent=debugAddress(d.address);
      row.meta.textContent=[control.group || '未分组',debugKindLabel(d.kind)].filter(Boolean).join(' · ');
      row.purpose.textContent=d.purpose || '用途待补充';row.features.textContent=d.features?`影响：${d.features}`:'影响功能待补充';
      row.status.textContent=status.label;row.status.dataset.tone=status.tone;row.hook.textContent=status.hookLabel;row.hook.dataset.tone=status.hook==='conflict'?'conflict':status.hook==='pending'?'pending':'neutral';
      row.detail.textContent=d.detail || (status.sampled?'':'等待游戏内观测');row.detail.hidden=!row.detail.textContent;
      row.age.textContent=!current?'正在等待当前页面快照':!status.sampled?'尚无运行时观测':status.ageMs<1000?'刚刚观测':`距上次观测 ${Math.floor(status.ageMs/1000)} 秒`;
      row.input.setAttribute('aria-label',`校验签名 · ${control.label || d.siteId} (${debugAddress(d.address)})`);row.input.disabled=store.closed || !current || !control.enabled || control.readonly || control.type!=='toggle';row.input.checked=Boolean(store.value(control,'toggle'));
      row.toggleState.textContent=debugToggleLabel(control,pending);row.toggleState.dataset.off=String(d.kind!=='system' && d.state!=='unused' && !control.checked && !pending);row.error.textContent=error;row.error.hidden=!error;row.element.classList.toggle('has-action-error',Boolean(error));
      placeAfter($('debugList'),row.element,after);after=row.element;
    }
    const blocked=all.filter(control=>debugStatus(control,state.receivedAt,now,current).state==='blocked').length,unknown=all.filter(control=>debugStatus(control,state.receivedAt,now,current).state==='unknown').length;
    $('debugSummary').textContent=`${controls.length} / ${all.length} 个入口 · ${blocked} 项受阻 · ${unknown} 项待观测`;
    $('emptyState').hidden=controls.length>0;$('debugPanel').hidden=controls.length===0;$('foldAll').hidden=true;
  }
  function render() {
    const category=CATEGORIES[selectedCategory],state=store.state,currentPage=pageKey(store.current.module,store.current.category)+'/'+selectedCategory;
    if(renderedPage!==currentPage){
      clearGroups();searchFeatureFolds.clear();
      for(const row of debugRows.values())row.element.remove();
      debugRows.clear();renderedPage=currentPage;
    }
    const navIndex=selectedCategory;
    navigationButtons.forEach((button,index) => { if (index === navIndex) button.setAttribute('aria-current','page'); else button.removeAttribute('aria-current'); });
    $('breadcrumb').textContent=category[0];$('pageTitle').textContent=category[0];
    $('pageDescription').textContent=category[1];
    $('version').textContent=store.shell.version||'正在连接…';
    const debugging=selectedCategory===10;
    $('settings').hidden=!state;$('debugTools').hidden=!debugging;
    $('debugPanel').hidden=!debugging||!state;
    $('search').placeholder=debugging?'搜索入口、地址或影响功能…':'搜索当前页面…';
    $('contentScroll').setAttribute('aria-label',debugging?'平台 Hook 探测与入口调试':'功能设置');
    $('emptyState').querySelector('h2').textContent=debugging?'没有匹配的入口':'没有匹配的设置';
    $('clearSearch').textContent=debugging?'清除搜索与筛选':'清除搜索';
    const selectedModule=targetFor(selectedCategory).module;
    const moduleState=store.shell.modules.find(module=>module.module===selectedModule);
    $('moduleToggleWrap').hidden=(selectedCategory!==0&&selectedCategory!==2)||!moduleState;
    if(moduleState){
      $('moduleToggle').checked=Boolean(moduleState.enabled);
      $('moduleToggle').disabled=store.closed||!moduleState.ready;
      $('moduleToggleLabel').textContent=moduleState.enabled?'模块已启用':'启用此模块';
    }
    const serviceReady=store.connected && store.shell.servicesReady && store.shell.modules.some(module=>module.ready); $('connectionDot').classList.toggle('ready',serviceReady && !store.closed); $('connectionText').textContent = store.closed ? '正在退出' : serviceReady ? '控制台就绪' : store.connected ? '模块初始化中' : '正在连接';
    $('reconnect').disabled=!store.canReconnect();
    $('debugSummary').hidden=!debugging||!state;
    const config = store.shell.config || {};
    $('retrySave').hidden=!config.failed; $('retrySave').disabled=!config.canRetry || Boolean(store.configRetryPending);
    $('retrySave').textContent=store.configRetryPending?'正在请求…':config.pending || config.busy?'保存中…':'重试保存';
    $('saveState').textContent = config.failed ? '保存失败' : store.pending.size ? '正在应用设置…' : config.pending || config.busy ? '保存中…' : store.drafts.size ? '正在编辑' : store.shell.config ? '已保存' : '设置自动保存'; $('pendingCount').textContent = store.pending.size ? `${store.pending.size} 项等待确认` : '';
    $('saveState').dataset.state=config.failed?'error':store.pending.size||config.pending||config.busy?'busy':store.drafts.size?'editing':store.shell.config?'saved':'idle';
    const globalError = String(store.shell.error || (config.failed ? config.error || '配置尚未保存，请重试或查看保存错误详情。' : '') || store.notice);
    $('globalNotice').textContent = globalError; $('globalNotice').hidden = !globalError;
    $('statusText').textContent = store.closed ? '正在关闭模块并保存设置…' : globalError || state?.status || (store.connected ? '操作会自动保存，独立功能可按需启用。' : '界面已就绪，正在等待模块状态。');
    $('loadingState').hidden = Boolean(state); $('loadingText').textContent = !bridge ? '此页面需要由红警工具箱打开。' : '正在等待功能模块状态…';
    if(!config.failed) render.lastConfigError='';
    if (config.failed && config.error && config.error !== render.lastConfigError) { render.lastConfigError = config.error; notify(config.error); }
    if (!state) { updateNoteHelp($('pageTitleBar'),category[0],[]); $('emptyState').hidden = true; $('foldAll').hidden = true; return; }
    if(debugging)renderDebug(state);
    else {
      const visibleControls=displayPageControls(state.controls,selectedCategory);
      $('emptyState').hidden=renderSettingsGroups(visibleControls,search);
      updateFoldAction();
    }
    if (store.errors.size) { const latest = [...store.errors.values()].at(-1); if (latest !== render.lastError) { render.lastError = latest; notify(latest); } }

  }
  bridge?.addEventListener('message',event=>{
    let message=event.data;if(typeof message==='string'){try{message=JSON.parse(message);}catch{return;}}
    if(!store.receive(message))return;
    if(message.kind==='shell'&&message.servicesReady&&!restoredNavigation){
      restoredNavigation=true;
      if(!userNavigated){
        const native=Number.isInteger(message.selectedCategory)?Math.max(0,Math.min(7,message.selectedCategory)):0;
        navigate(Number.isInteger(message.pageIndex) && message.pageIndex>=0 && message.pageIndex<CATEGORIES.length
          ? message.pageIndex : restoredIndex(native,message.videoSection),true);
      }
    }
  });
  global.addEventListener('beforeunload',() => stopCapture());
  // Relative sample age keeps advancing if the owner/game stops publishing.
  global.setInterval(()=>{if(selectedCategory===10 && store.state)schedule();},1000);
  store.ready(); schedule();
})(globalThis);
