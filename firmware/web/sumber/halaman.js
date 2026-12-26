// Dipakai kedua rancangan. Bagian "ALAT TIRUAN" nanti diganti data asli dari ESP32; sisanya tetap.
const $=(q,r=document)=>r.querySelector(q),$$=(q,r=document)=>[...r.querySelectorAll(q)];
const f=(x,n=1)=>x.toLocaleString('id-ID',{minimumFractionDigits:n,maximumFractionDigits:n});
const jam=i=>String(i/12|0).padStart(2,'0')+'.'+String(i%12*5).padStart(2,'0');

const N=288;
let S={},F={},DATA=Array(N).fill(null),LALU=Array(N).fill(null),MENTAH=[],putus=false,gagal=0,slotR=-1,penuh=false;   // S = data alat, F = pilihan formulir
const kiniI=()=>{const d=new Date();return d.getHours()*12+(d.getMinutes()/5|0)};
let sandi='';try{sandi=sessionStorage.sandi||''}catch{}

async function minta(url,o={}){const c=new AbortController(),t=setTimeout(()=>c.abort(),6000);try{return await fetch(url,{...o,signal:c.signal})}finally{clearTimeout(t)}}
// Semua perubahan lewat sini. Bila alat meminta sandi, tanyakan lalu ulangi.
async function kirimKe(url,isi,ok){
  try{
    const r=await minta(url,{method:'POST',headers:{'X-Sandi':sandi,...(typeof isi=='string'&&{'Content-Type':'text/plain'})},body:isi}),t=await r.text();
    if(r.status==401){mintaSandi(()=>kirimKe(url,isi,ok),sandi!='');return}
    pesan(r.ok?ok:t.replace('DITOLAK: ','Ditolak: '),r.ok);if(r.ok)await ambil();return r.ok&&t
  }catch{pesan('Alat tidak menjawab. Periksa sambungan.',false)}
}
const kirim=s=>kirimKe('/api/perintah',s,'Terkirim: '+s);
function mintaSandi(lagi,salah){const d=$('#mintaSandi'),i=$('#sandiSetelan');$('p',d).textContent=salah?'Sandi salah, coba lagi.':'Alat ini dikunci. Masukkan sandi setelan.';i.value='';
  $('form',d).onsubmit=e=>{if(e.submitter?.value!='ya')return;sandi=i.value;try{sessionStorage.sandi=sandi}catch{}setTimeout(lagi)};d.showModal()}
async function ambil(){
  try{const r=await minta('/api/data');if(!r.ok)throw 0;S=await r.json();gagal=0;putus=false;if(!penuh){penuh=true;isiForm()}
    const sl=S.nyala/300|0;if(sl!=slotR)await ambilRiwayat(sl)}
  catch{if(++gagal>2)putus=true}
  tampil();
}
// Alat tidak punya jam. Tiap baris berisi "detik sejak menyala"; browser menghitung jam setempatnya.
async function ambilRiwayat(sl){
  const r=await minta('/api/riwayat');if(!r.ok)return;const t=await r.text(),k0=Date.now()-S.nyala*1000,h0=new Date();h0.setHours(0,0,0,0);
  const d=Array(N).fill(null),l=Array(N).fill(null);MENTAH=[];
  for(const b of t.split('\n')){if(!b)continue;const c=b.split(';'),w=new Date(k0+(c[0]-150)*1000),x={p:+c[1],vb:+c[2],ib:+c[3],vp:+c[4],pwm:+c[5],t:c[6]?+c[6]:null};
    MENTAH.push([w,x]);const i=w.getHours()*12+(w.getMinutes()/5|0),hr=new Date(w);hr.setHours(0,0,0,0);const u=Math.round((h0-hr)/864e5);if(u==0)d[i]=x;else if(u==1)l[i]=x}
  for(const a of[d,l])for(let i=1;i<N-1;i++)if(!a[i]&&a[i-1]&&a[i+1])a[i]=a[i-1];
  DATA=d;LALU=l;slotR=sl;$$('[data-tabel]').forEach(tabelJam);
}

const KATA={METER:'Pengisian mati',TUNGGU:'Menunggu',ISI:'Mengisi',JEDA:'Jeda gangguan',KUNCI:'Terkunci'};
const wh=d=>d.reduce((s,r)=>s+Math.max(0,r?.p||0)/12,0),v=(x,n)=>x==null?'–':f(x,n);
const G={p:['Daya ke baterai','W',0],vb:['Tegangan baterai','V',2],ib:['Arus baterai','A',1],vp:['Tegangan panel','V',1],pwm:['Posisi PWM','%',1],t:['Suhu MOSFET','°C',0]};
const SEBAB={'-':'tidak ada','SENSOR':'sensor INA226 tidak terbaca','ALARM OV':'alarm tegangan lebih','V LEBIH':'tegangan baterai lebih','I LEBIH':'arus lebih','PV LEBIH':'tegangan panel lebih','PANAS':'terlalu panas','ALE PUTUS':'jalur ALE putus','ARUS BALIK':'arus balik','ARUS KECIL':'arus terlalu kecil'};
const NILAI={
  daya:()=>v(S.vbat*S.ibat,0),vbat:()=>v(S.vbat,2),ibat:()=>v(S.ibat,2),vpv:()=>v(S.vpv,1),pwm:()=>v(S.duty/20.48,1),
  status:()=>putus?'Alat tidak menjawab':!penuh?'Menghubungkan':KATA[S.st]||S.st,
  tahap:()=>putus?'angka di bawah adalah bacaan terakhir':!penuh?'':S.st=='ISI'?(S.sapu?'mencari titik daya terbaik':'tahap '+S.th.toLowerCase()):S.st=='JEDA'||S.st=='KUNCI'?SEBAB[S.sb]:!S.aki?'baterai belum diatur':S.st=='TUNGGU'?'memeriksa tegangan panel dan baterai':'hanya mengukur',
  wh:()=>f(wh(DATA),0),isiKata:()=>S.isi?'Matikan pengisian':'Nyalakan pengisian',
  jarKata:()=>({router:'Router '+S.ssid,ap:'WiFi alat sendiri',cadangan:'Router hilang, memakai WiFi alat',mencari:'Mencari router'})[S.jarSt]||'',
  haKata:()=>({mati:'mati',router:'butuh router',sambung:'terkirim',mencari:'mencari broker'})[S.haSt]||'',
  kunciKata:()=>S.kunci?'Setelan sudah dikunci. Lupa sandi: ketik hapussandi lewat USB.':'Belum ada sandi: siapa pun di WiFi yang sama bisa mengubah setelan.'};
const durasi=d=>d>=86400?(d/86400|0)+' h '+(d/3600%24|0)+' j':(d/3600|0)+' j '+(d/60%60|0)+' m';
const RESET={1:'listrik baru masuk',3:'program',4:'program macet (panic)',5:'watchdog',6:'watchdog kendali',7:'watchdog',9:'tegangan turun'};
const RISET=[['PWM (IN)',()=>S.duty+' / 2048'],['Batas PWM',()=>'60 sampai 1884'],['Akhir SD',()=>S.sd>=2048?'2048 (penuh)':S.sd+' / 2048'],['PV_ON (Q3)',()=>S.pvOn?'menyala':'mati'],
 ['Target tegangan',()=>S.target?f(S.target,2)+' V':'belum diatur'],['Batas lebih',()=>S.lebih?f(S.lebih,1)+' V':'belum diatur'],['Batas arus',()=>f(S.arus,0)+' A'],['Gangguan terakhir',()=>SEBAB[S.sb]||S.sb],
 ['Siklus maks',()=>S.siklus+' / 2000 µs'],['Jarak siklus maks',()=>S.jeda+' µs'],['Sensor INA226',()=>S.sensor?'normal':'tidak terbaca'],['Suhu MOSFET',()=>S.suhu==null?'tidak ada sensor':f(S.suhu,1)+' °C'],['Kipas',()=>S.kipas?'menyala':'mati'],
 ['Total terisi',()=>f(S.ahIsi,2)+' Ah · '+f(S.whIsi,0)+' Wh'],['Total terpakai',()=>f(S.ahPakai,2)+' Ah · '+f(S.whPakai,0)+' Wh'],['Kalibrasi V · I · PV',()=>[S.kalV,S.kalI,S.kalPv].map(x=>f(x,3)).join(' · ')],['Nol arus',()=>f(S.kalNol,3)+' A'],
 ['Layar',()=>S.layarNama],['Sinyal WiFi',()=>S.rssi?S.rssi+' dBm':'pemancar sendiri'],['Alamat',()=>S.ip],['Memori bebas',()=>f(S.memori/1024,0)+' KB'],['Menyala selama',()=>durasi(S.nyala)],['Sebab menyala',()=>RESET[S.reset]||'kode '+S.reset],['Firmware',()=>'v'+S.versi]];
const HA=['Tegangan baterai','Arus baterai','Daya','Energi terisi','Energi terpakai','Ah terisi','Tegangan panel','Posisi PWM','Akhir SD','Target tegangan','Status','Tahap','Gangguan','PV_ON','Suhu MOSFET','Kipas','Siklus maks','Sinyal WiFi'];

let H=null;                                   // titik waktu yang sedang ditunjuk; null = terbaru
const gambar2=[];
function grafik(el,k,o={}){
  let w=0,h=0;const L=40,R=10,T=10,B=o.tanpaJam?8:24,X=i=>L+i/(N-1)*(w-L-R);
  const g={el,k,set(x){g.k=x;g.gbr()},gbr(){
    w=el.clientWidth;h=el.clientHeight;if(!w)return;
    const K=kiniI(),A=x=>x.map(r=>r?r[g.k]:null),d=A(DATA),l=A(LALU),nol=!/vb/.test(g.k);if(penuh&&!putus)d[K]={p:S.vbat*S.ibat,vb:S.vbat,ib:S.ibat,vp:S.vpv,pwm:S.duty/20.48,t:S.suhu}[g.k];
    const semua=[...d,...l].filter(x=>x!=null);if(!semua.length)semua.push(0);let mx0=Math.max(...semua),mn0=nol?Math.min(0,...semua):Math.min(...semua);if(mx0-mn0<.2)mx0=mn0+(nol?10:.2);
    const langk=[.1,.2,.5,1,2,5,10,20,25,50,100].find(s=>(mx0-mn0)/s<=(h>150?4:2.4))||Math.ceil((mx0-mn0)/400)*100,mn=Math.floor(mn0/langk)*langk,mx=Math.ceil(mx0/langk)*langk;
    const Y=v=>T+(1-(v-mn)/(mx-mn))*(h-T-B),jl=a=>{let s='',p=0;a.forEach((v,i)=>{if(v==null)p=0;else{s+=(p?'L':'M')+X(i).toFixed(1)+' '+Y(v).toFixed(1);p=1}});return s},
     lu=a=>{let s='',m=-1;for(let i=0;i<=N;i++){const ada=i<N&&a[i]!=null;if(ada&&m<0)m=i;if(!ada&&m>=0){s+=jl(a.map((v,n)=>n>=m&&n<i?v:null))+`L${X(i-1)} ${Y(0)}L${X(m)} ${Y(0)}Z`;m=-1}}return s};
    let s='';for(let v=mn;v<=mx+1e-6;v+=langk)s+=`<line x1="${L}" x2="${w-R}" y1="${Y(v)}" y2="${Y(v)}" class="gr"/><text x="${L-7}" y="${Y(v)+4}" text-anchor="end">${f(v,langk<1?1:0)}</text>`;
    if(!o.tanpaJam)for(let t=0;t<=24;t+=w<520?6:3)s+=`<text x="${X(Math.min(t*12,N-1))}" y="${h-5}" text-anchor="${t?t==24?'end':'middle':'start'}">${String(t).padStart(2,'0')}.00</text>`;
    s+=`<path d="${jl(l)}" class="lalu"/>`;
    if(o.isi&&nol)s+=`<path d="${lu(d)}" class="luas"/>`;
    s+=`<path d="${jl(d)}" class="grs"/>`;
    const i=H??K;s+=`<line x1="${X(i)}" x2="${X(i)}" y1="${T}" y2="${h-B}" class="tj"/>`;if(d[i]!=null)s+=`<circle cx="${X(i)}" cy="${Y(d[i])}" r="5" class="ttk"/>`;
    el.innerHTML=s;const[nm,u,n]=G[g.k];el.setAttribute('aria-label',`Grafik ${nm} hari ini, tekan panah kiri atau kanan untuk membaca nilai`);
    if(o.baca)o.baca.innerHTML=`<b>${d[i]!=null?f(d[i],n)+' '+u:'belum ada'}</b> <span>jam ${jam(i)}${l[i]!=null?` · kemarin ${f(l[i],n)} ${u}`:''}</span>`;
  }};
  const pilih=i=>{H=i==null?null:Math.max(0,Math.min(N-1,i));gambar2.forEach(x=>x.gbr())};
  el.tabIndex=0;el.setAttribute('role','img');
  el.addEventListener('pointermove',e=>pilih(Math.round((e.clientX-el.getBoundingClientRect().left-L)/(w-L-R)*(N-1))));
  el.addEventListener('pointerleave',()=>pilih(null));
  el.addEventListener('keydown',e=>{const a={ArrowLeft:-1,ArrowRight:1}[e.key];if(a){e.preventDefault();pilih((H??kiniI())+a*3)}});
  const ro=new ResizeObserver(()=>g.gbr());ro.observe(el);gambar2.push(g);return g;
}
function tabelJam(el){el.innerHTML='<thead><tr><th>Jam</th><th>Daya</th><th>Baterai</th><th>Panel</th><th>PWM</th></tr></thead><tbody>'+
  DATA.map((r,i)=>i%12||!r?'':`<tr><td>${jam(i)}</td><td>${f(r.p,0)} W</td><td>${f(r.vb,2)} V</td><td>${f(r.vp,1)} V</td><td>${f(r.pwm,1)}%</td></tr>`).join('')+'</tbody>'}
function csv(){const n2=x=>String(x).padStart(2,'0'),u=new Blob(['waktu;daya_W;vbat_V;ibat_A;vpanel_V;pwm_persen;suhu_C\n'+MENTAH.map(([w,x])=>[`${w.getFullYear()}-${n2(w.getMonth()+1)}-${n2(w.getDate())} ${n2(w.getHours())}:${n2(w.getMinutes())}`,x.p,x.vb,x.ib,x.vp,x.pwm,x.t??''].join(';')).join('\n')],{type:'text/csv'});
  const a=document.createElement('a');a.href=URL.createObjectURL(u);a.download='mppt-48-jam.csv';a.click()}

function pesan(t,ok){const p=$('#pesan');p.textContent=t;p.className=ok?'on':'on tolak';clearTimeout(pesan.t);pesan.t=setTimeout(()=>p.className='',ok?3000:6000)}
function tanya(judul,isi,ya){const d=$('#tanya');$('h2',d).textContent=judul;$('p',d).textContent=isi;$('form',d).onsubmit=e=>{if(e.submitter?.value=='ya')ya();setTimeout(tampil)};d.oncancel=()=>setTimeout(tampil);d.showModal()}

const jamLog=t=>{const d=new Date(Date.now()-(S.nyala-t)*1000);return String(d.getHours()).padStart(2,'0')+'.'+String(d.getMinutes()).padStart(2,'0')};
function isiForm(){F={jar:S.jar,ha:S.ha};$('#ssid').value=S.ssid;$('#apnama').value=S.apnama;$('#mqhost').value=S.host;$('#mqport').value=S.port;$('#mquser').value=S.pengguna}
function tampil(){
  document.body.classList.toggle('putus',putus||!penuh);
  $$('[data-v]').forEach(e=>e.textContent=penuh||/status|tahap/.test(e.dataset.v)?NILAI[e.dataset.v]():'–');
  if(!penuh)return;
  $$('[data-r]').forEach(e=>e.textContent=RISET[e.dataset.r][1]());
  $$('[data-set]').forEach(b=>{const[c,a]=b.dataset.set.split(' ');b.setAttribute('aria-pressed',String((c in F?F:S)[c])==a)});
  $$('[data-log]').forEach(e=>e.replaceChildren(...S.log.map(([t,x])=>{const l=document.createElement('li'),b=document.createElement('b');b.textContent=jamLog(t);l.append(b,' '+x);return l})));
  document.body.dataset.st=S.st;document.body.dataset.jar=F.jar;$('#saklar').disabled=putus;
  const a=$('#arus');if(!a.matches(':active,:focus')&&!$('#tanya').open)a.value=S.arus;$('#arusN').textContent=a.value+' A';
  $('#elko').textContent=+a.value>20?'Perlu 3 elko masukan.':+a.value>10?'Perlu 2 elko masukan.':'Cukup 1 elko masukan.';
  gambar2.forEach(g=>g.gbr());pulsa();
}
const nilai=(...n)=>new URLSearchParams(n.map(([k,i])=>[k,$(i).value.trim()]));
function mulai(){
  $$('[data-riset]').forEach(e=>e.innerHTML=RISET.map((r,i)=>`<div><dt>${r[0]}</dt><dd data-r="${i}"></dd></div>`).join(''));
  $$('[data-ha]').forEach(e=>e.innerHTML=HA.map(x=>`<li>${x}</li>`).join(''));
  document.addEventListener('click',async e=>{const b=e.target.closest('button');if(!b)return;const s=b.dataset.set;
    if(s){const[c,a]=s.split(' ');
      if(c in F){F[c]=c=='ha'?+a:a;tampil();return}
      if(String(S[c])==a)return;
      if(c=='aki'||c=='jenis')tanya(c=='aki'?`Ganti sistem ke ${a} V?`:`Ganti jenis ke ${a=='lfp'?'LiFePO4':'AGM'}?`,'Pengisian akan dimatikan. Pastikan pilihan ini cocok dengan baterai yang terpasang, karena salah pilih bisa merusak baterai.',()=>kirim(s));
      else kirim(s)}
    if(b.id=='saklar')kirim('isi '+(S.isi?0:1));
    if(b.id=='csv')csv();
    if(b.dataset.kirim=='nolenergi')tanya('Nolkan hitungan energi?','Total Ah dan Wh di alat kembali ke 0. Grafik harian tidak berubah.',()=>kirim('nolenergi'));else if(b.dataset.kirim)kirim(b.dataset.kirim);
    if(b.id=='kalKirim'){const c=$('#kalJenis').value;kirim(c=='nol'?c:c+' '+$('#kalNilai').value.trim().replace(',','.'))}
    if(b.id=='simpanJar'){const p=nilai(['ssid','#ssid'],['sandi','#sandi'],['apnama','#apnama'],['apsandi','#apsandi'],['kunci','#kunci']);p.set('jar',F.jar);const baru=$('#kunci').value;
      const lanjut=async()=>{const t=await kirimKe('/api/jaringan',p,'Jaringan tersimpan');if(!t)return;if(baru){sandi=baru;try{sessionStorage.sandi=baru}catch{}}['#sandi','#apsandi','#kunci'].forEach(i=>$(i).value='');
        if(t.includes('pindah'))$('#jarInfo').textContent=F.jar=='router'?'Alat sedang pindah ke router. Sambungkan HP ke router yang sama, lalu buka http://mppt.local atau alamat yang tampil di OLED. Bila gagal, WiFi alat menyala lagi dalam sekitar 1 menit.':'Alat membuka WiFi sendiri. Sambungkan HP ke WiFi alat, lalu buka http://192.168.4.1.'};
      F.jar!=S.jar||(F.jar=='router'&&$('#ssid').value!=S.ssid)?tanya('Pindah jaringan?','Halaman ini akan terputus sebentar. Pengisian tetap berjalan.',lanjut):lanjut()}
    if(b.id=='simpanHa'){const p=nilai(['host','#mqhost'],['port','#mqport'],['pengguna','#mquser'],['psandi','#mqsandi']);p.set('ha',F.ha);kirimKe('/api/ha',p,'Home Assistant tersimpan').then(t=>t&&($('#mqsandi').value=''))}});
  $('#arus').addEventListener('input',tampil);
  $('#arus').addEventListener('change',e=>{const x=+e.target.value;e.target.blur();x>10&&x>S.arus?tanya(`Batas arus ${x} A?`,`Perlu ${x>20?3:2} elko masukan di PCB daya. Naikkan bertahap sambil mengukur suhu.`,()=>kirim('arus '+x)):kirim('arus '+x)});
  $('#kalJenis').addEventListener('change',e=>$('#kalNilai').disabled=e.target.value=='nol');
  const detak=async()=>{if(!document.hidden)await ambil();setTimeout(detak,1000)};tampil();detak();
}
