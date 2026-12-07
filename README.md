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

JWT RS256 проверяется каждым сервисом (подпись, exp, iss, aud, sub, тип Bearer). Публичные ключи получаются через внутренний адрес Keycloak; кэшируются и обновляются. Доверенный issuer — https://localhost:8443/auth/realms/msa2026; аудитория msa-api. Caddy не принимает решений об авторизации. Service1 передаёт пользовательский токен при обращении к Service2 через внутренний Caddy. Внутренние HTTP/JWKS каналы не защищены TLS; это осознанное упрощение изолированного учебного окружения, а не production-архитектура. Нет mTLS, Vault и token exchange. Передача пользовательского токена не является аутентификацией сервиса. В production необходимы защищённые внутренние каналы, отдельные аудитории/идентичности, защита JWKS и секретов. Роли из ранее выданного токена действуют до его истечения.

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
