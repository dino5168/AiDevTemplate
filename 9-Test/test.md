# 系統登入流程說明

這是一段用 **Markdown** 寫的普通說明文字，下面直接內嵌一張圖表：

```mermaid
flowchart TD
    A[輸入帳號密碼] --> B{驗證是否通過?}
    B -->|是| C[進入主畫面]
    B -->|否| D[顯示錯誤訊息]
```

## 流程圖測試
```mermaid
sequenceDiagram
    participant C as Client
    participant S as Server
    participant D as Database

    C->>S: Request
    activate S
    S->>D: Query
    activate D
    D-->>S: Response
    deactivate D
    S-->>C: Result
    deactivate S

    Note over C,S: HTTPS Connection
    Note over S,D: Internal Network
```