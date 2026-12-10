# @aiglass/sdk (TypeScript / JavaScript)

AiGlass 안경 앱 SDK. Node 22+ 와 브라우저(폰 포함)에서 같은 코드로 동작합니다.
자세한 안내는 저장소의 `sdk/README.md`, API는 `sdk/docs/API.md`.

```bash
npm install && npm run build     # dist/
npm test                         # Python 시뮬레이터를 띄워 e2e 테스트 (python3 + aiglass 필요)
```

```ts
import { Glasses, ui } from '@aiglass/sdk';
import { fileTokenStore, terminalPin } from '@aiglass/sdk/node';   // Node 전용

const g = await Glasses.connect({ app: { id: 'dev.me.hello', name: '안녕' }, tokenStore: fileTokenStore(), onPin: terminalPin });
await g.render(ui.center('안녕하세요!'));
await g.launch();
g.on('input', (e) => console.log(e));
```

브라우저에서는 `tokenStore`·`onPin`을 생략하면 localStorage와 `prompt` 창을 씁니다.
