"""Validate pre-native input and a preparation receipt, never movement acceptance."""
import argparse
import hashlib
import json
from pathlib import Path
import analyze_portal_group_probe as g


def word(value):
    g.require(type(value) is int and 0 <= value <= 0xffffffff, 'invalid word')
    return value


def failure(f):
    stages=('none','precheck','create-convex','compile-model','validate-model','release-model')
    reasons=('none','invalid-input','poisoned','null-result','exception','unexpected-vtable')
    g.require(f['stage'] in stages and f['reason'] in reasons,'unknown failure stage/reason')
    for k in ('piece','convexesCreated','exceptionCode','result','expectedVtable','observedVtable'):word(f[k])
    g.require(type(f['ownershipKnown']) is bool and f['convexesCreated']<=512,'invalid failure ownership/count')
    g.require((f['stage']=='none')==(f['reason']=='none'),'missing failure detail')
    g.require((f['exceptionCode']!=0)==(f['reason']=='exception'),'exception code mismatch')
    if f['stage']=='none':
        g.require(f['ownershipKnown'] and f['piece']==0xffffffff and all(f[k]==0 for k in ('convexesCreated','exceptionCode','result','expectedVtable','observedVtable')),'successful boundary has failure detail')
    if f['reason']=='unexpected-vtable':g.require(f['stage']=='validate-model' and f['observedVtable']!=f['expectedVtable'],'vtable failure mismatch')
    return f


def analyze(raw, receipt):
    rows=[json.loads(line) for line in raw.decode('utf-8-sig').splitlines() if line.strip()]
    g.require(len(rows)==7,'missing input models/footer')
    h,end=rows[0],rows[-1];r=receipt
    g.require(h['schema']==r['schema']=='c02-group-preparation-1' and h['type']=='input' and r['type']=='receipt','preparation schema required')
    g.require(h['readonly'] is True and h['captureStarted'] is False and r['captureStarted'] is False,'preparation is not an active capture')
    g.require(end.get('complete') is True and end.get('models')==5 and r.get('complete') is True,'truncated evidence')
    g.require(all(h[k]==r[k] for k in ('attempt','build','generation')),'pair identity mismatch')
    g.require(word(h['attempt'])>0 and word(h['generation'])>0 and word(h['thread'])>0 and h['entrySide'] in (0,1),'invalid identity')
    g.require(h['moduleSha']==g.v._movement.MODULE_SHA+['fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf'],'module identity mismatch')
    g.require(isinstance(h['map'],str) and bool(h['map']) and isinstance(h['build'],str),'missing map/build')
    g.require(hashlib.sha256(raw).hexdigest()==r['inputSha256'],'input SHA mismatch')
    g.require(isinstance(r['inputFile'],str) and bool(r['inputFile']),'missing input filename')
    for key in ('renderFrames','collisionFrames'):
        g.require(len(h[key])==2,'missing frames')
        for f in h[key]:g.vector(f['center']);g.vector(f['angles'])
    models=rows[1:-1];geometry_issues=[]
    for i,m in enumerate(models):
        g.require(m['type']=='model' and m['group']==i,'model order mismatch')
        g.require(m['sourceSide']==(1-h['entrySide'] if i==4 else h['entrySide']),'model source mismatch')
        # Invalid native input is evidence too. Validate the serialization first;
        # topology/constructor limits are diagnostic observations, not data loss.
        g.require(isinstance(m['pieces'],list),'missing pieces')
        for p in m['pieces']:
            g.require(type(p['brush']) is int and type(p['contents']) is int,'invalid piece identity encoding')
            for plane in p['planes']:
                g.vector(plane['normal']);g.require(isinstance(plane['distance'],(int,float)),'invalid plane distance encoding')
                g.require(len(plane['source'])==5 and all(type(x) is int for x in plane['source']),'invalid provenance encoding')
            for k in ('vertices','lines','refs','polygons'):g.words(p[k],len(p[k]))
            g.require(len(p['vertices'])%3==0 and len(p['polygons'])%4==0,'partial native element')
        try:g.meshes(m['pieces'])
        except ValueError as e:geometry_issues.append(dict(group=i,issue=str(e)))
        g.require(m['empty']==(not m['pieces']),'empty mismatch')
        for k in ('origin','angles'):g.vector(g.v.floats(g.words(m[k],3)))
    for k in ('created','destroyed','errors','failedGroup'):word(r[k])
    for k in ('ready','restartRequired','ownershipKnown'):g.require(type(r[k]) is bool,'invalid receipt flags')
    g.require(r['ownershipKnown']==(not r['restartRequired']),'unknown poisoned ownership required')
    g.require(r['created']<=5 and r['destroyed']<=r['created'],'invalid lifecycle counters')
    g.words(r['models'],5);first=failure(r['firstFailure'])
    seen=set();freed=errors=0
    for c in r['cleanup']:
        i=c['group'];g.require(type(i) is int and 0<=i<5 and i not in seen,'invalid cleanup group');seen.add(i)
        word(c['before']);word(c['after']);g.require(c['before']>0 and type(c['ok']) is bool,'invalid cleanup result')
        f=failure(c['failure']);g.require(c['after']==r['models'][i],'retained pointer mismatch')
        if c['ok']:
            g.require(c['after']==0 and f['stage']=='none','successful cleanup mismatch');freed+=1
        else:
            g.require(c['after']==c['before'] and f['stage']=='release-model' and f['result']==c['before'],'failed cleanup mismatch')
            g.require(f['reason'] in ('poisoned','invalid-input','exception') and not f['ownershipKnown'] and f['piece']==0xffffffff
                      and all(f[k]==0 for k in ('convexesCreated','expectedVtable','observedVtable')),'invalid release failure boundary');errors+=1
    g.require(freed==r['destroyed'] and errors==r['errors'],'cleanup counter mismatch')
    retained=sum(bool(p) for p in r['models'])
    if r['ready']:
        g.require(not geometry_issues,'ready with invalid geometry')
        g.require(r['reason']=='ready' and first['stage']=='none' and r['failedGroup']==0xffffffff,'ready failure mismatch')
        g.require(not r['restartRequired'] and not r['cleanup'] and r['created']==sum(not m['empty'] for m in models)==retained,'ready ownership mismatch')
        g.require(all(bool(ptr)==(not m['empty']) for ptr,m in zip(r['models'],models)),'ready model mapping mismatch')
    else:
        g.require(r['reason'] in ('native-build','portal-pair-changed','map-generation-changed','bsp-state-changed','cpp-exception','receipt-write'),'unknown preparation failure')
        if r['reason']=='native-build':
            i=r['failedGroup'];g.require(i<5 and first['stage'] not in ('none','release-model'),'missing first build failure')
            expected={j for j,m in enumerate(models[:i]) if not m['empty']}
            g.require(r['created']==len(expected),'build prefix count mismatch')
            stage=first['stage'];pieces=len(models[i]['pieces'])
            if stage=='precheck':
                g.require(first['reason'] in ('invalid-input','poisoned') and first['convexesCreated']==0
                          and (first['piece']==0xffffffff or first['piece']<pieces),'invalid precheck boundary')
                g.require(first['ownershipKnown']==(first['reason']=='invalid-input'),'invalid precheck ownership')
                if first['reason']=='poisoned':g.require(r['restartRequired'],'poisoned precheck requires restart')
            else:
                g.require(r['restartRequired'] and not first['ownershipKnown'] and pieces>0,'native failure must remain poisoned')
                if stage=='create-convex':
                    g.require(first['piece']<pieces and first['convexesCreated']==first['piece'],'convex failure index mismatch')
                else:
                    g.require(first['piece']==0xffffffff and first['convexesCreated']==pieces,'compiled convex inventory mismatch')
                if stage=='validate-model':
                    g.require(first['reason'] in ('unexpected-vtable','exception') and first['result']>0 and first['expectedVtable']>0,'invalid validation boundary')
                    expected.add(i)
                else:g.require(first['reason'] in ('null-result','exception'),'invalid native failure reason')
            if stage!='validate-model':
                g.require(all(first[k]==0 for k in ('result','expectedVtable','observedVtable')),'unreturned native result')
        else:
            g.require(r['failedGroup']==0xffffffff and first['stage']=='none','unexpected native failure group')
            nonempty=[i for i,m in enumerate(models) if not m['empty']]
            g.require(r['created']<=len(nonempty),'created exceeds model inventory')
            if r['reason']!='cpp-exception':g.require(r['created']==len(nonempty),'post-build refusal missing models')
            expected=set(nonempty[:r['created']])
        before={c['group']:c['before'] for c in r['cleanup']}
        g.require(set(before)==expected,'cleanup groups differ from reached native models')
        if first['stage']=='validate-model':g.require(before[r['failedGroup']]==first['result'],'failed model return differs from cleanup pointer')
        g.require(all(not ptr or i in before for i,ptr in enumerate(r['models'])),'retained model missing cleanup evidence')
        # A non-null failed compile/validation result is not counted as a successful model.
        extra=bool(r['failedGroup']<5 and before.get(r['failedGroup']))
        g.require(len(before)==r['created']+extra and retained==len(before)-freed,'retained inventory mismatch')
    return dict(schema=h['schema'],quality='complete',preparationReady=r['ready'],captureStarted=False,
        attempt=h['attempt'],map=h['map'],firstFailure=first,cleanup=r['cleanup'],restartRequired=r['restartRequired'],
        retainedModels=retained,ownershipKnown=r['ownershipKnown'],geometryIssues=geometry_issues,replacementApproved=False,
        interpretation='Complete diagnostic evidence can describe a failed preparation; no native ownership recovery or gameplay acceptance.')


def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('input',type=Path);ap.add_argument('receipt',type=Path);ap.add_argument('--output',type=Path)
    args=ap.parse_args()
    try:r=analyze(args.input.read_bytes(),json.loads(args.receipt.read_text(encoding='utf-8-sig')))
    except (ValueError,KeyError,TypeError,OSError,IndexError) as e:print(f'Invalid preparation evidence: {e}');return 2
    text=json.dumps(r,ensure_ascii=False,indent=2)+'\n'
    if args.output:args.output.write_text(text,encoding='utf-8')
    print(text,end='');return 0 if r['preparationReady'] else 3


if __name__=='__main__':raise SystemExit(main())
