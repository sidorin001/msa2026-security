"""Acceptance test; pass --ca for local CA, omit for publicly trusted certificates."""
import argparse, base64, json, ssl, urllib.request, urllib.parse, urllib.error, time
p=argparse.ArgumentParser()
p.add_argument("--ca",help="PEM CA certificate for local TLS; omit for system trust")
p.add_argument("--base",default="https://localhost:8443")
p.add_argument("--expiry",action="store_true")
a=p.parse_args()
ctx=ssl.create_default_context(cafile=a.ca)
def request(path, token=None, data=None):
    headers={"Authorization":"Bearer "+token} if token else {}
    req=urllib.request.Request(a.base+path,data=data,headers=headers)
    try:
        with urllib.request.urlopen(req,context=ctx,timeout=15) as r:
            return r.status,json.loads(r.read()),r.headers
    except urllib.error.HTTPError as e:
        return e.code,None,e.headers
def token(user):
    data=urllib.parse.urlencode(dict(grant_type="password",client_id="msa-test",username=user,password="demo-"+user+"-123")).encode()
    code,body,_=request("/auth/realms/msa2026/protocol/openid-connect/token",data=data)
    assert code==200, (user,code)
    return body["access_token"]
def check(path,t,status,ids=None):
    s,b,h=request("/api/v1/"+path,t)
    assert s==status,(path,s,status)
    if ids is not None: assert [x["id"] for x in b]==ids,(path,b)
    return h
for _ in range(60):
    try:
        alice=token("alice");break
    except (OSError,AssertionError): time.sleep(2)
else: raise RuntimeError("Keycloak not ready")
bob=token("bob"); admin=token("admin"); norole=token("norole")
check("groups",None,401);check("items",None,401)
check("groups",norole,403);check("items",norole,403)
check("groups",alice,200,[1,2]);check("items",alice,200,[1,2,3,4,5])
check("groups/3",alice,404);check("groups/3/items",alice,404);check("items/6",alice,404)
check("items?group_id=3",alice,200,[]);check("groups/2/items",alice,200,[3,4,5])
check("groups",bob,200,[3,4]);check("items",bob,200,[6,7,8,9,10])
check("groups/4/items",bob,200,[]);check("groups/1",bob,404)
check("groups",admin,200,[1,2,3,4]);check("items",admin,200,list(range(1,11)))
parts=alice.split("."); claims=json.loads(base64.urlsafe_b64decode(parts[1]+"="*(-len(parts[1])%4)));claims["realm_access"]={"roles":["admin"]};parts[1]=base64.urlsafe_b64encode(json.dumps(claims).encode()).decode().rstrip("=")
tampered=".".join(parts)
check("groups",tampered,401);check("items",tampered,401)
instances={check("items",alice,200,[1,2,3,4,5]).get("X-Service2-Instance") for _ in range(6)}
assert len(instances)==2,instances
if a.expiry:
    time.sleep(125);check("groups",alice,401);check("items",alice,401)
print("Security acceptance passed")
