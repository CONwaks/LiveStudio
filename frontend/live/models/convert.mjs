// safetensors Whisper -> ggml, after whisper.cpp/models/convert-h5-to-ggml.py
import fs from 'fs';
const [,,dir,ref,out]=process.argv;
const J=f=>JSON.parse(fs.readFileSync(dir+'/'+f,'utf8'));
const h=J('config.json'),vocab=J('vocab.json');
const fd=fs.openSync(dir+'/model.safetensors','r');const rd=(o,n)=>{const b=Buffer.alloc(n);let g=0;while(g<n){const r=fs.readSync(fd,b,g,n-g,o+g);if(!r)throw Error('short file');g+=r}return b};
const hl=Number(rd(0,8).readBigUInt64LE());const meta=JSON.parse(rd(8,hl).toString());delete meta.__metadata__;
const w=fs.openSync(out,'w');const put=b=>fs.writeSync(w,b);const i32=(...a)=>{const b=Buffer.alloc(4*a.length);a.forEach((v,i)=>b.writeInt32LE(v,4*i));put(b)};
i32(0x67676d6c,h.vocab_size,h.max_source_positions,h.d_model,h.encoder_attention_heads,h.encoder_layers,h.max_target_positions,h.d_model,h.decoder_attention_heads,h.decoder_layers,h.num_mel_bins,1);
// the mel filters are the same in every 80-band model
const r=fs.openSync(ref,'r');const fh=Buffer.alloc(8);fs.readSync(r,fh,0,8,48);const nm=fh.readInt32LE(0),nf=fh.readInt32LE(4);if(nm!==h.num_mel_bins||nf!==201)throw Error('filters '+nm+'x'+nf);
const fl=Buffer.alloc(nm*nf*4);fs.readSync(r,fl,0,fl.length,56);put(fh);put(fl);
const bs=[];for(const[a,b]of[[33,126],[161,172],[174,255]])for(let i=a;i<=b;i++)bs.push(i);const cs=[...bs];let n=0;for(let b=0;b<256;b++)if(!bs.includes(b)){bs.push(b);cs.push(256+n++)}
const dec=new Map(cs.map((c,i)=>[String.fromCodePoint(c),bs[i]]));
const toks=Object.entries(vocab).sort((a,b)=>a[1]-b[1]);
i32(toks.length);let odd=0;toks.forEach(([t],i)=>{if(vocab[t]!==i)throw Error('gap at '+i);const b=[...t].every(c=>dec.has(c))?Buffer.from([...t].map(c=>dec.get(c))):(odd++,Buffer.from(t));i32(b.length);put(b)});
const m={'self_attn.k_proj':'attn.key','self_attn.q_proj':'attn.query','self_attn.v_proj':'attn.value','self_attn.out_proj':'attn.out','self_attn_layer_norm':'attn_ln','encoder_attn.q_proj':'cross_attn.query','encoder_attn.k_proj':'cross_attn.key','encoder_attn.v_proj':'cross_attn.value','encoder_attn.out_proj':'cross_attn.out','encoder_attn_layer_norm':'cross_attn_ln',fc1:'mlp.0',fc2:'mlp.2',final_layer_norm:'mlp_ln'};
const top={'encoder.layer_norm.bias':'encoder.ln_post.bias','encoder.layer_norm.weight':'encoder.ln_post.weight','encoder.embed_positions.weight':'encoder.positional_embedding','decoder.layer_norm.bias':'decoder.ln.bias','decoder.layer_norm.weight':'decoder.ln.weight','decoder.embed_positions.weight':'decoder.positional_embedding','decoder.embed_tokens.weight':'decoder.token_embedding.weight'};
const f2h=new Float32Array(1),u=new Uint32Array(f2h.buffer);
const half=v=>{f2h[0]=v;const x=u[0],s=(x>>>16)&0x8000;let e=((x>>>23)&255)-112,q=x&0x7fffff;if(e>=31)return s|0x7bff;if(e<=0){if(e<-10)return s;q|=0x800000;const sh=14-e;let r=q>>>sh;const rem=q&((1<<sh)-1),hf=1<<(sh-1);if(rem>hf||(rem===hf&&(r&1)))r++;return s|r}let r=(e<<10)|(q>>>13);const rem=q&0x1fff;if(rem>0x1000||(rem===0x1000&&(r&1)))r++;return s|r};
const unhalf=v=>{const s=v&0x8000?-1:1,e=(v>>10)&31,f=v&1023;return e?s*2**(e-15)*(1+f/1024):s*2**-24*f};
let count=0;const types=new Set();
for(const[src,t]of Object.entries(meta)){if(src==='proj_out.weight')continue;let p=src.split('.').slice(1);let name;
 if(p[1]==='layers'){const k=p.slice(3,-1).join('.');if(!m[k])throw Error(src);name=[p[0],'blocks',p[2],m[k],p.at(-1)].join('.')}else{name=p.join('.');name=top[name]||name}
 types.add(t.dtype);const[a,b]=t.data_offsets,raw=rd(8+hl+a,b-a);let shape=t.shape.filter(d=>d!==1);if(/^encoder\.conv[12]\.bias$/.test(name))shape=[shape[0],1];
 const full=shape.length<2||/conv[12]\.bias$|positional_embedding$/.test(name);const N=t.shape.reduce((x,y)=>x*y,1);let data;
 const isH=t.dtype==='F16';if(!isH&&t.dtype!=='F32')throw Error(t.dtype);
 if(full){if(isH){data=Buffer.alloc(N*4);for(let i=0;i<N;i++)data.writeFloatLE(unhalf(raw.readUInt16LE(i*2)),i*4)}else data=raw}
 else if(isH)data=raw;else{const F=new Float32Array(raw.buffer,raw.byteOffset,N),H=new Uint16Array(N);for(let i=0;i<N;i++)H[i]=half(F[i]);data=Buffer.from(H.buffer)}
 const nb=Buffer.from(name);i32(shape.length,nb.length,full?0:1,...[...shape].reverse());put(nb);put(data);count++}
fs.closeSync(w);console.log(count,'tensors',[...types],'odd tokens',odd,'tokens',toks.length,fs.statSync(out).size);
