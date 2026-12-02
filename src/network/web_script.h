#ifndef WEB_SCRIPT_H
#define WEB_SCRIPT_H

#include <Arduino.h>

const char WEB_JS[] PROGMEM = R"rawliteral(
  var savedNetworks = [];
  var scData = { auto: 1, active_id: -1, lamp_online: false, lamp_on: false, lamp_ovr: false, rules: [], nodes: [] };
  var scOpenEdit = {};
  var scBusy = false;
  var DAYS = ['Mon','Tue','Wed','Thu','Fri','Sat','Sun'];
  var MODES = ['OFF', 'WARM 3000K', 'COOL 6000K', 'MIX 4500K'];
  var LAMPS = [{ id: 0, name: 'Lamp #1 (Ridy)' }];

  function openTab(tabId, btnId) {
    document.getElementById('tab_sys').className = 'tab-content';
    document.getElementById('tab_sc').className = 'tab-content';
    document.getElementById('tab_cfg').className = 'tab-content';
    document.getElementById('btn_sys').className = 'tab-btn';
    document.getElementById('btn_sc').className = 'tab-btn';
    document.getElementById('btn_cfg').className = 'tab-btn';
    document.getElementById(tabId).className = 'tab-content active';
    document.getElementById(btnId).className = 'tab-btn active';
    if (tabId === 'tab_sc') {
      scBusy = false;
      loadScenes();
    }
  }

  function loadTelemetry(callback) {
    var xhr = new XMLHttpRequest();
    xhr.open('GET', '/api/telemetry?t=' + Date.now(), true);
    xhr.onreadystatechange = function() {
      if (xhr.readyState === 4) {
        if (xhr.status === 200) {
          try {
            var d = JSON.parse(xhr.responseText);
            document.getElementById('ip_badge').innerText = d.ip || 'ONLINE';
            document.getElementById('m_uptime').innerText = d.uptime || '--';
            document.getElementById('m_cpu').innerText = d.temp + ' C / ' + d.cpu + ' MHz';
            document.getElementById('m_env').innerText = d.room_t + 'C / ' + d.room_h + '% | ' + d.lux + ' lx';
            document.getElementById('m_free_ram').innerText = d.free_kb + ' KB';
            document.getElementById('m_used_ram').innerText = d.used_kb + ' / ' + d.total_kb + ' KB';
            document.getElementById('m_min_ram').innerText = d.min_kb + ' KB';
            document.getElementById('m_net').innerText = d.rssi + ' dBm | #' + d.boots;
            document.getElementById('m_i2c').innerText = (d.sht_ok ? 'SHT31 OK' : 'SHT ERR') + ' | ' + (d.bh_ok ? 'BH1750 OK' : 'BH ERR');

            var box = document.getElementById('log_box');
            box.innerHTML = '';
            if (d.logs && d.logs.length > 0) {
              for (var i = 0; i < d.logs.length; i++) {
                var item = d.logs[i];
                var div = document.createElement('div');
                div.className = item.lvl === 1 ? 'log-net' : (item.lvl === 2 ? 'log-err' : 'log-info');
                div.innerText = item.txt;
                box.appendChild(div);
              }
            } else {
              box.innerText = 'No logs yet.';
            }
          } catch (e) {
            document.getElementById('log_box').innerText = 'JSON Error: ' + e.message;
          }
        } else {
          document.getElementById('log_box').innerText = 'HTTP Status: ' + xhr.status;
        }
        if (callback) callback();
      }
    };
    xhr.send();
  }

  function minToTime(m) {
    var hh = Math.floor(m / 60);
    var mm = m % 60;
    return (hh < 10 ? '0' : '') + hh + ':' + (mm < 10 ? '0' : '') + mm;
  }

  function timeToMin(t) {
    var parts = t.split(':');
    return (parseInt(parts[0], 10) || 0) * 60 + (parseInt(parts[1], 10) || 0);
  }

  function loadScenes() {
    if (scBusy) return;
    scBusy = true;
    var lampBadge = document.getElementById('sc_lamp_lbl');
    if (lampBadge) lampBadge.innerText = 'Requesting /api/scenes...';

    var xhr = new XMLHttpRequest();
    xhr.open('GET', '/api/scenes?t=' + Date.now(), true);
    xhr.timeout = 4000;
    xhr.onreadystatechange = function() {
      if (xhr.readyState === 4) {
        scBusy = false;
        if (xhr.status === 200) {
          try {
            scData = JSON.parse(xhr.responseText);
            renderScenes();
          } catch (e) {
            if (lampBadge) {
              lampBadge.innerText = 'JSON err: ' + e.message;
              lampBadge.style.color = 'var(--grapefruit)';
            }
          }
        } else {
          if (lampBadge) {
            lampBadge.innerText = 'HTTP Error: ' + xhr.status;
            lampBadge.style.color = 'var(--grapefruit)';
          }
        }
      }
    };
    xhr.ontimeout = function() {
      scBusy = false;
      if (lampBadge) {
        lampBadge.innerText = 'Timeout (4s) on /api/scenes';
        lampBadge.style.color = 'var(--grapefruit)';
      }
    };
    xhr.send();
  }

  function renderScenes() {
    var autoChk = document.getElementById('chk_sc_auto');
    if (autoChk) autoChk.checked = (scData.auto === 1);

    var actRule = null;
    for (var k = 0; k < scData.rules.length; k++) {
      if (scData.rules[k].i === scData.active_id) {
        actRule = scData.rules[k];
        break;
      }
    }

    var lbl = document.getElementById('sc_live_lbl');
    if (!scData.auto) {
      lbl.innerText = 'ENGINE: PAUSED';
      lbl.style.color = 'var(--grapefruit)';
    } else if (actRule) {
      lbl.innerText = 'ACTIVE: #' + (actRule.i + 1) + ' ' + actRule.n;
      lbl.style.color = 'var(--cyan)';
    } else {
      lbl.innerText = 'ENGINE: IDLE (NO MATCH)';
      lbl.style.color = 'var(--muted)';
    }

    var lampBadge = document.getElementById('sc_lamp_lbl');
    var uBtn = document.getElementById('btn_unlock_ovr');
 if (!scData.lamp_online) {
   lampBadge.innerText = 'Lamp #1: OFFLINE';
   lampBadge.style.color = 'var(--muted)';
   if (uBtn) uBtn.style.display = 'none';
 } else if (scData.lamp_ovr) {
   lampBadge.innerText = 'Lamp #1: OVR LOCKED';
   lampBadge.style.color = 'var(--grapefruit)';
   if (uBtn) uBtn.style.display = 'inline-block';
 } else {
   lampBadge.innerText = 'Lamp #1: ' + (scData.lamp_on ? 'ON' : 'OFF');
   lampBadge.style.color = 'var(--lime)';
   if (uBtn) uBtn.style.display = 'none';
 }

    var box = document.getElementById('sc_list');
    box.innerHTML = '';

    for (var idx = 0; idx < scData.rules.length; idx++) {
      var r = scData.rules[idx];
      var isLive = (scData.auto === 1 && scData.active_id === r.i);
      var modeCol = r.m === 1 ? 'var(--grapefruit)' : (r.m === 2 ? 'var(--cyan)' : 'var(--text)');
      var luxTxt = r.ls === 0 ? 'Any lux' : '< ' + r.lx + ' lx (+' + r.hy + ')';
      var radTxt = r.rm === 0 ? 'Ignore radar' : 'Radar ON';

      var dChips = '';
      for (var di = 0; di < DAYS.length; di++) {
        dChips += '<span class="chip ' + ((r.d & (1 << di)) ? 'on' : '') + '" onclick="toggleBit(' + idx + ',\'d\',' + di + ')">' + DAYS[di] + '</span>';
      }

      var luxChips = '';
      var radChips = '';
      for (var ni = 0; ni < scData.nodes.length; ni++) {
        var nd = scData.nodes[ni];
        if (nd.hl) {
          luxChips += '<span class="chip ' + ((r.ls & (1 << nd.id)) ? 'on' : '') + '" onclick="toggleBit(' + idx + ',\'ls\',' + nd.id + ')">' + nd.lbl + ' (' + nd.lux + ' lx)</span>';
        }
        if (nd.hr) {
          radChips += '<span class="chip ' + ((r.rm & (1 << nd.id)) ? 'on' : '') + '" onclick="toggleBit(' + idx + ',\'rm\',' + nd.id + ')">' + nd.lbl + '</span>';
        }
      }

      var lampChips = '';
      for (var li = 0; li < LAMPS.length; li++) {
        var lp = LAMPS[li];
        lampChips += '<span class="chip warm ' + ((r.lm & (1 << lp.id)) ? 'on' : '') + '" onclick="toggleBit(' + idx + ',\'lm\',' + lp.id + ')">' + lp.name + '</span>';
      }

      var modeOpts = '';
      for (var mi = 0; mi < MODES.length; mi++) {
        modeOpts += '<option value="' + mi + '"' + (r.m === mi ? ' selected' : '') + '>' + MODES[mi] + '</option>';
      }

      var multiLuxHtml = '';
      if ((r.ls & (r.ls - 1)) !== 0) {
        multiLuxHtml = '<div style="margin-bottom:8px;"><label class="ed-lbl">Multi-Lux Logic</label>' +
          '<select class="ed-inp" onchange="scData.rules[' + idx + '].lc=parseInt(this.value,10)">' +
          '<option value="0"' + (r.lc === 0 ? ' selected' : '') + '>MIN (Darkest sensor triggers)</option>' +
          '<option value="1"' + (r.lc === 1 ? ' selected' : '') + '>AVG (Average of selected)</option>' +
          '</select></div>';
      }

      var card = document.createElement('div');
      card.className = 'sc-card' + (isLive ? ' is-live' : '') + (!r.e ? ' is-off' : '');
      card.innerHTML =
        '<div class="sc-head">' +
          '<div class="sc-title"><span style="color:var(--muted)">#' + (idx + 1) + '</span> ' + r.n + (isLive ? ' <span class="badge-live">ACTIVE</span>' : '') + '</div>' +
          '<div style="display:flex;gap:4px;">' +
            (idx > 0 ? '<button type="button" class="btn-sm" onclick="moveRule(' + idx + ',-1)">&#9650;</button>' : '') +
            (idx < scData.rules.length - 1 ? '<button type="button" class="btn-sm" onclick="moveRule(' + idx + ',1)">&#9660;</button>' : '') +
            '<button type="button" class="btn-sm" style="color:' + (r.e ? 'var(--cyan)' : 'var(--muted)') + '" onclick="toggleEn(' + idx + ')">' + (r.e ? 'ON' : 'OFF') + '</button>' +
          '</div>' +
        '</div>' +
        '<div class="sc-meta">' +
          '<span><b>' + minToTime(r.t1) + ' - ' + minToTime(r.t2) + '</b></span>' +
          '<span><b>' + luxTxt + '</b></span>' +
          '<span><b>' + radTxt + '</b></span>' +
        '</div>' +
        '<div class="sc-act">' +
          '<span>&#10140; <b style="color:' + modeCol + '">' + MODES[r.m] + ' &middot; ' + r.b + '%</b></span>' +
          '<div style="display:flex;gap:6px;">' +
            '<button type="button" class="btn-sm" onclick="testRule(' + idx + ')">Test 5s</button>' +
            '<button type="button" class="btn-sm" onclick="toggleEdit(' + idx + ')">Edit</button>' +
          '</div>' +
        '</div>' +
        '<div id="ed_' + idx + '" class="sc-edit' + (scOpenEdit[idx] ? ' open' : '') + '">' +
          '<div class="ed-grid">' +
            '<div><label class="ed-lbl">Scenario Name</label><input type="text" class="ed-inp" maxlength="19" value="' + r.n + '" onchange="scData.rules[' + idx + '].n=this.value"></div>' +
            '<div><label class="ed-lbl">Light Mode</label><select class="ed-inp" onchange="scData.rules[' + idx + '].m=parseInt(this.value,10);renderScenes()">' + modeOpts + '</select></div>' +
            '<div><label class="ed-lbl">Start Time</label><input type="time" class="ed-inp" value="' + minToTime(r.t1) + '" onchange="scData.rules[' + idx + '].t1=timeToMin(this.value)"></div>' +
            '<div><label class="ed-lbl">End Time</label><input type="time" class="ed-inp" value="' + minToTime(r.t2) + '" onchange="scData.rules[' + idx + '].t2=timeToMin(this.value)"></div>' +
            '<div><label class="ed-lbl">Max Lux (Trigger)</label><input type="number" class="ed-inp" min="0" max="10000" value="' + r.lx + '" onchange="scData.rules[' + idx + '].lx=parseInt(this.value,10)||0"></div>' +
            '<div><label class="ed-lbl">Hysteresis (+Lux)</label><input type="number" class="ed-inp" min="0" max="250" value="' + r.hy + '" onchange="scData.rules[' + idx + '].hy=parseInt(this.value,10)||0"></div>' +
          '</div>' +
          '<div style="margin-bottom:10px;">' +
            '<label class="ed-lbl">Brightness: <b style="color:var(--grapefruit)" id="bri_val_' + idx + '">' + r.b + '%</b></label>' +
            '<input type="range" min="0" max="100" step="5" value="' + r.b + '" style="width:100%;accent-color:var(--grapefruit);" oninput="scData.rules[' + idx + '].b=parseInt(this.value,10);document.getElementById(\'bri_val_' + idx + '\').innerText=this.value+\'%\'">' +
          '</div>' +
          '<div style="margin-bottom:8px;"><label class="ed-lbl">Days of Week</label><div class="chip-row">' + dChips + '</div></div>' +
          '<div style="margin-bottom:8px;"><label class="ed-lbl">Lux Sensors (Empty = Any Lux)</label><div class="chip-row">' + luxChips + '</div></div>' +
          multiLuxHtml +
          '<div style="margin-bottom:8px;"><label class="ed-lbl">Presence Radars (OR Logic)</label><div class="chip-row">' + radChips + '</div></div>' +
          '<div><label class="ed-lbl">Target Lamps</label><div class="chip-row">' + lampChips + '</div></div>' +
        '</div>';
      box.appendChild(card);
    }
  }

  function toggleBit(idx, key, bit) {
    scData.rules[idx][key] ^= (1 << bit);
    renderScenes();
  }

  function toggleEn(idx) {
    scData.rules[idx].e = scData.rules[idx].e ? 0 : 1;
    renderScenes();
  }

  function toggleEdit(idx) {
    scOpenEdit[idx] = !scOpenEdit[idx];
    var el = document.getElementById('ed_' + idx);
    if (el) {
      el.className = 'sc-edit' + (scOpenEdit[idx] ? ' open' : '');
    }
  }

  function moveRule(idx, dir) {
    var t = scData.rules[idx];
    scData.rules[idx] = scData.rules[idx + dir];
    scData.rules[idx + dir] = t;
    for (var i = 0; i < scData.rules.length; i++) {
      scData.rules[i].i = i;
    }
    var o1 = scOpenEdit[idx];
    scOpenEdit[idx] = scOpenEdit[idx + dir];
    scOpenEdit[idx + dir] = o1;
    renderScenes();
  }

  function toggleAuto() {
    var chk = document.getElementById('chk_sc_auto');
    scData.auto = (chk && chk.checked) ? 1 : 0;
    saveScenes();
  }

function testRule(idx) {
    var msg = document.getElementById('sc_msg');
    msg.innerText = 'TESTING #' + (idx + 1) + ' FOR 5s...';
    var xhr = new XMLHttpRequest();
    xhr.open('GET', '/api/scenes/test?id=' + idx + '&t=' + Date.now(), true);
    xhr.withCredentials = true;
    xhr.onreadystatechange = function() {
      if (xhr.readyState === 4) {
        setTimeout(function() { msg.innerText = ''; loadScenes(); }, 5200);
      }
    };
    xhr.send();
  }

  function unlockOvr() {
    var msg = document.getElementById('sc_msg');
    msg.innerText = 'UNLOCKING OVR...';
    var xhr = new XMLHttpRequest();
    xhr.open('GET', '/api/scenes/unlock?t=' + Date.now(), true);
    xhr.withCredentials = true;
    xhr.onreadystatechange = function() {
    if (xhr.readyState === 4) 
    {
    setTimeout(function()
     { msg.innerText = ''; loadScenes(); }, 1000);}
    };
    xhr.send();
  }

  function saveScenes() {
    var msg = document.getElementById('sc_msg');
    msg.innerText = 'SAVING TO NVS...';
    var xhr = new XMLHttpRequest();
    xhr.open('POST', '/api/scenes/save?t=' + Date.now(), true);
    xhr.withCredentials = true;
    xhr.setRequestHeader('Content-Type', 'application/json');
    xhr.onreadystatechange = function() {
      if (xhr.readyState === 4) {
        msg.innerText = (xhr.status === 200) ? 'SAVED TO NVS!' : ('ERR HTTP ' + xhr.status);
        if (xhr.status === 200) loadScenes();
        setTimeout(function() { msg.innerText = ''; }, 3000);
      }
    };
    xhr.send(JSON.stringify({ auto: scData.auto, rules: scData.rules }));
  }

  function renderWifiList() {
    var list = document.getElementById('wifi_list');
    list.innerHTML = '';
    if (savedNetworks.length === 0) {
      list.innerHTML = '<div style="color:#757575; font-size:12px;">No saved networks yet.</div>';
      return;
    }
    for (var i = 0; i < savedNetworks.length; i++) {
      var net = savedNetworks[i];
      var row = document.createElement('div');
      row.className = 'wifi-item';
      row.innerHTML = '<span><b>' + (i + 1) + '.</b> ' + net.ssid + '</span>' +
                      '<button type="button" class="del-btn" onclick="removeWifi(' + i + ')">X</button>';
      list.appendChild(row);
    }
  }

  function addWifi() {
    var s = document.getElementById('new_ssid').value.trim();
    var p = document.getElementById('new_pass').value;
    if (!s) return;
    if (savedNetworks.length >= 6) {
      alert('Maximum 6 Wi-Fi networks allowed!');
      return;
    }
    savedNetworks.push({ ssid: s, pass: p });
    document.getElementById('new_ssid').value = '';
    document.getElementById('new_pass').value = '';
    renderWifiList();
  }

  function removeWifi(idx) {
    savedNetworks.splice(idx, 1);
    renderWifiList();
  }

  function loadConfig() {
    var xhr = new XMLHttpRequest();
    xhr.open('GET', '/api/config?t=' + Date.now(), true);
    xhr.onreadystatechange = function() {
      if (xhr.readyState === 4 && xhr.status === 200) {
        try {
          var d = JSON.parse(xhr.responseText);
          document.getElementById('cfg_city').value = d.city || 'Kyiv';
          document.getElementById('cfg_radar_en').checked = (d.radar_en === true);
          document.getElementById('cfg_eco_wifi').checked = (d.eco_wifi === true);
          document.getElementById('cfg_screen_delay').value = d.screen_delay;
          document.getElementById('cfg_lux_thresh').value = d.lux_thresh;
          document.getElementById('cfg_lamp_delay').value = d.lamp_delay;
          document.getElementById('cfg_lamp_auto').checked = (d.lamp_auto === true);
          document.getElementById('cfg_lamp_url').value = d.lamp_url || '';
          document.getElementById('cfg_lamp_key').value = d.lamp_key || '';
          savedNetworks = d.networks || [];
          renderWifiList();
        } catch (e) {}
      }
    };
    xhr.send();
  }

  function saveSettings() {
    var payload = {
      city: document.getElementById('cfg_city').value.trim(),
      admin_pass: document.getElementById('cfg_admin_pass').value,
      radar_en: document.getElementById('cfg_radar_en').checked,
      eco_wifi: document.getElementById('cfg_eco_wifi').checked,
      screen_delay: parseInt(document.getElementById('cfg_screen_delay').value),
      lux_thresh: parseInt(document.getElementById('cfg_lux_thresh').value),
      lamp_delay: parseInt(document.getElementById('cfg_lamp_delay').value),
      lamp_auto: document.getElementById('cfg_lamp_auto').checked,
      lamp_url: document.getElementById('cfg_lamp_url').value.trim(),
      lamp_key: document.getElementById('cfg_lamp_key').value.trim(),
      networks: savedNetworks
    };
    document.getElementById('save_msg').innerText = 'SAVING CONFIGURATION...';
    var xhr = new XMLHttpRequest();
    xhr.open('POST', '/api/save', true);
    xhr.setRequestHeader('Content-Type', 'application/json');
    xhr.onreadystatechange = function() {
      if (xhr.readyState === 4) {
        document.getElementById('save_msg').innerText = 'SAVED! REBOOTING...';
      }
    };
    xhr.send(JSON.stringify(payload));
  }

  window.onload = function() {
    loadTelemetry(function() {
      loadConfig();
    });
    setInterval(function() { loadTelemetry(null); }, 5000);
  };
)rawliteral";

#endif // WEB_SCRIPT_H
