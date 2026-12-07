"""JWT verification against a single configured issuer, with bounded JWKS caching."""
import os
import uuid
import jwt

ISSUER = os.environ["JWT_ISSUER"]
AUDIENCE = os.environ["JWT_AUDIENCE"]
JWKS = jwt.PyJWKClient(os.environ["JWT_JWKS_URL"], cache_jwk_set=True, lifespan=60, timeout=3)

class Unauthorized(Exception):
    pass

class Forbidden(Exception):
    pass

def authenticate(authorization):
    try:
        if not authorization or not authorization.startswith("Bearer ") or len(authorization) > 16384:
            raise Unauthorized()
        token = authorization[7:]
        if not token or " " in token:
            raise Unauthorized()
        header = jwt.get_unverified_header(token)
        if header.get("alg") != "RS256" or not isinstance(header.get("kid"), str) or not header["kid"]:
            raise Unauthorized()
        key = JWKS.get_signing_key_from_jwt(token)
        if key.key_type != "RSA" or key.algorithm_name != "RS256":
            raise Unauthorized()
        claims = jwt.decode(token, key.key, algorithms=["RS256"], audience=AUDIENCE,
                            issuer=ISSUER, options={"require": ["exp", "iss", "aud", "sub"]})
        if claims.get("typ") != "Bearer":
            raise Unauthorized()
        subject = str(uuid.UUID(claims["sub"]))
        roles = claims.get("realm_access", {}).get("roles", [])
        if not isinstance(roles, list):
            raise Unauthorized()
    except (jwt.PyJWTError, ValueError, TypeError, AttributeError, KeyError) as exc:
        raise Unauthorized() from exc
    if "admin" in roles:
        return subject, True
    if "user" in roles:
        return subject, False
    raise Forbidden()
