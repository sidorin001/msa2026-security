# msa2026-security

Учебное расширение [msa2026-docker](https://github.com/sidorin001/msa2026-docker). Две прикладные роли: `user` — чтение своих объектов, `admin` — чтение всех. Keycloak, Caddy, Service1 (C++/Qt), две реплики Service2 (FastAPI), PostgreSQL DB1/DB2, отдельная БД Keycloak и pgAdmin.

## Запуск (локальный одноразовый стенд)

```sh
git clone https://github.com/sidorin001/msa2026-security.git
cd msa2026-security
cp .env.example .env
# Замените все CHANGE_ME в .env
docker compose config --quiet
docker compose up --build -d --wait --wait-timeout 240
docker compose cp gateway:/data/caddy/pki/authorities/local/root.crt ./caddy-root.crt
```

Дождитесь готовности Keycloak (при первом запуске это может занять несколько минут). Импортируйте `caddy-root.crt` в доверенные корневые сертификаты браузера/ОС только для этого стенда. Удалите доверие после демонстрации. Откройте https://localhost:8443/demo/. Админ-консоль Keycloak: https://localhost:8443/auth/admin/ (kc-admin и пароль из .env). PgAdmin: https://localhost:8443/pgadmin/.

| Пользователь | Учебный пароль | Роль | Группы |
|---|---|---|---|
| alice | demo-alice-123 | user | 1, 2 |
| bob | demo-bob-123 | user | 3, 4 |
| admin | demo-admin-123 | admin | все |
| norole | demo-norole-123 | нет | 403 |

norole нужен только для проверки отсутствия роли; дополнительных прикладных ролей нет. Пароли публичные и предназначены исключительно для локальной демонстрации. Не публикуйте стенд в сети. Realm импортируется при первом запуске; идентификаторы sub фиксированы.

## Настройка адреса и сертификатов Gateway

В `.env` (создаётся из `.env.example`) предусмотрены:

```dotenv
GATEWAY_BIND=127.0.0.1
GATEWAY_PORT=8443
GATEWAY_NAME=localhost
GATEWAY_TLS_MODE=internal
```

- `GATEWAY_BIND` — IP хоста Docker, на котором публикуется порт; `0.0.0.0` открывает порт на всех IPv4-интерфейсах.
- `GATEWAY_PORT` — внешний HTTPS-порт; внутри контейнера Caddy продолжает слушать 443.
- `GATEWAY_NAME` — имя DNS для URL и сертификата (без схемы, порта или пути).
- `GATEWAY_TLS_MODE=internal` — локальный CA Caddy, как и прежде.

По умолчанию origin формируется как `https://<GATEWAY_NAME>:<GATEWAY_PORT>`. Для стандартного HTTPS-порта 443 явно задайте `GATEWAY_ORIGIN=https://<GATEWAY_NAME>` без `:443`, чтобы issuer и URI точно совпадали с адресом браузера. Это необязательное переопределение; при смене имени/порта удалите устаревшее значение либо обновите его одновременно.

### Публичный сертификат ACME (например, Let's Encrypt)

Пример конфигурации (замените домен и email своими):

```dotenv
GATEWAY_BIND=0.0.0.0
GATEWAY_PORT=443
GATEWAY_NAME=msa.example.org
GATEWAY_ORIGIN=https://msa.example.org
GATEWAY_TLS_MODE=acme
GATEWAY_ACME_CA=https://acme-v02.api.letsencrypt.org/directory
GATEWAY_ACME_EMAIL=admin@example.org
```

Caddy автоматически получает и обновляет сертификат. Используется TLS-ALPN-01: публичные DNS A/AAAA должны указывать на доступный шлюз, а внешний TCP 443 — доходить до Caddy без промежуточного завершения TLS. Если Docker публикует иной порт, необходим проброс внешнего 443 на этот порт. HTTP-01 намеренно выключен: внутренний HTTP-порт 80 обслуживает межсервисные вызовы и не публикуется. DNS-01 не настроен. `localhost` не является публичным доменом для Let's Encrypt.

Укажите URL ACME directory другого провайдера в `GATEWAY_ACME_CA`, если он поддерживает TLS-ALPN-01. Если CA требует External Account Binding, используйте `GATEWAY_TLS_MODE=acme_eab` и заполните `GATEWAY_ACME_EAB_KEY_ID` / `GATEWAY_ACME_EAB_MAC_KEY`. Для ACME-режимов укажите контактный email. Для пробной выдачи Let's Encrypt можно указать `https://acme-staging-v02.api.letsencrypt.org/directory` (тестовый сертификат не доверен обычными браузерами).

```sh
docker compose config --quiet
docker compose run --rm --no-deps gateway caddy validate --config /etc/caddy/Caddyfile --adapter caddyfile
docker compose up -d
docker compose logs -f gateway
```

Для публично доверенного сертификата не требуется импортировать корневой CA Caddy. Тест: `python3 tests/security.py --base https://msa.example.org` (для локального CA дополнительно `--ca caddy-root.crt`). Сертификаты, ключи и данные ACME сохраняются в volume caddy-data. Не удаляйте его при обычных обновлениях.

**Важно:** не публикуйте этот учебный стенд в Интернет без предварительного изменения демонстрационных паролей, ограничения административных интерфейсов, отключения тестового password grant и оценки защиты внутренних HTTP-каналов. Наличие публичного сертификата не делает стенд production-ready. При локальных занятиях оставляйте bind на loopback.

### Смена адреса уже работающего стенда

Keycloak импортирует realm только при его отсутствии. Новый origin автоматически применяется к KC_HOSTNAME и JWT_ISSUER всех API-сервисов; для ранее импортированного realm необходимо отдельно изменить настройки клиента `msa-web` в админ-консоли Keycloak: Valid redirect URIs = `<origin>/demo/`, Web origins = `<origin>`, Valid post logout redirect URIs = `<origin>/demo/`. Удалите старые URL. При наличии Realm frontend URL обновите и его. Для нового стенда эти параметры подставляются при импорте realm из GATEWAY_ORIGIN. Пересоздавать базы данных для смены адреса не требуется.

## Архитектура
```mermaid
flowchart TD
  U[Browser / curl] -->|HTTPS| G[Caddy]
  G --> K[Keycloak]
  K --> KD[(Keycloak DB)]
  G --> S1[Service1 Qt]
  S1 --> D1[(DB1 groups)]
  S1 -->|Bearer token| G
  G --> A[Service2 A]
  G --> B[Service2 B]
  A --> D2[(DB2 items)]
  B --> D2
  S1 -. JWKS .-> K
  A -. JWKS .-> K
  B -. JWKS .-> K
```

JWT RS256 проверяется каждым сервисом (подпись, exp, iss, aud, sub, тип Bearer). Публичные ключи получаются через внутренний адрес Keycloak; кэшируются и обновляются. Доверенный issuer — <origin>/auth/realms/msa2026 (по умолчанию https://localhost:8443/auth/realms/msa2026); аудитория msa-api. Caddy не принимает решений об авторизации. Service1 передаёт пользовательский токен при обращении к Service2 через внутренний Caddy. Внутренние HTTP/JWKS каналы не защищены TLS; это осознанное упрощение изолированного учебного окружения, а не production-архитектура. Нет mTLS, Vault и token exchange. Передача пользовательского токена не является аутентификацией сервиса. В production необходимы защищённые внутренние каналы, отдельные аудитории/идентичности, защита JWKS и секретов. Роли из ранее выданного токена действуют до его истечения.

## API и владение

`groups.owner_id` и `items.owner_id` — UUID из проверенного `sub`, не из пользовательских заголовков. Данные согласованы при seed, записи и смена владельца не реализованы. Оба сервиса самостоятельно применяют ограничения SQL. Admin обходит фильтр владельца, но не проверку токена. Чужой единичный объект: 404; отсутствующий/испорченный JWT: 401; нет прикладной роли: 403. Списки фильтруются, неизвестная/чужая группа в прямом фильтре items возвращает [].

GET endpoints сохранены: /api/v1/groups, /api/v1/groups/{id}, /api/v1/groups/{id}/items, /api/v1/items, /api/v1/items/{id}, /api/v1/items?group_id={id}. Health/readiness не публикуются наружу.

## Демонстрация

Откройте страницу /demo/, нажмите «Войти через Keycloak» (Authorization Code + PKCE), выберите пользователя и вызовите groups/items. Смените пользователя, сравните результаты. Запрос /api/v1/groups/3/items от Alice возвращает 404, от Bob — 200. Admin видит все объекты. Страница показывает информацию из токена только для иллюстрации; реальную проверку выполняют сервисы. В браузере не хранится refresh token.

Для CLI-тестов предусмотрен отдельный клиент msa-test с Direct Access Grants; это учебный способ получения токена, не рекомендуемый для production. Основной клиент msa-web использует PKCE.

```sh
python3 tests/security.py --ca caddy-root.crt
python3 tests/security.py --ca caddy-root.crt --expiry
docker compose stop service2-v1-a
# После 5–10 с: проверьте Items в веб-интерфейсе, затем
docker compose start service2-v1-a
```

Сохранена балансировка round robin с активными проверками. DB2 общая для обеих реплик. Остановите окружение командой docker compose down. Сброс всех учебных данных: docker compose down -v (удаляет volumes).

## Статус проверки

Исходники подготовлены на базе msa2026-docker. Сборка и интеграционные тесты должны быть проверены на машине с Docker; успешный запуск не заявлен. Проверки в tests/security.py предназначены для локального стенда. Лицензия GPL-3.0-only.
