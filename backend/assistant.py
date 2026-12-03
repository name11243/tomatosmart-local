"""Local Ollama chat assistant for the control web backend.

Answers general knowledge questions (soilless tomato growing, platform usage,
MQTT/device basics) with the locally installed qwen model. Unlike the
Neo4j-grounded knowledge Q&A, answers here are not backed by knowledge-base
sources, so every answer is returned with an explicit notice and the device
context is only the real snapshot handed in by the caller.
"""
import json
import os
import time

import httpx

# Share the single generation gate with local_ai so two CPU generations never
# starve the classroom machine at the same time.
from .local_ai import local_ai


class AssistantUnavailable(Exception):
    pass


SYSTEM = """你是“智慧劳动与科技教育平台”的本地 AI 知识助手，运行在教室电脑的 Ollama 上，模型是 qwen。
用简洁、准确的中文回答番茄水培、劳动教育、平台使用、MQTT 与设备常识等问题。
必须遵守：
1. 涉及设备实测数值（pH、EC、水温、液位、光照、空气温湿度）时，只能引用用户消息里提供的“环境上下文”；
   没有上下文或 is_stale=true 时，明确说“当前未获取有效实测读数”，不得编造数字或把历史值当作当前值。
2. 不宣称执行设备动作，不给出可直接下发的控制报文；需要操作设备时提示用户到“设备物联”页面操作。
3. 不确定的知识明确说“不确定/需要核实”，不得编造教材、数据、文献或产地。
4. 回答控制在 6 句话以内，必要时用短列表；不要输出 JSON 或代码块，除非用户明确要求。
"""


class Assistant:
    @property
    def base_url(self):
        return os.getenv('HYDRO_OLLAMA_URL', 'http://127.0.0.1:11434').rstrip('/')

    @property
    def model(self):
        return os.getenv('HYDRO_LLM_MODEL', 'qwen3.5:4b')

    def status(self):
        try:
            with httpx.Client(timeout=5, trust_env=False) as client:
                response = client.get(self.base_url + '/api/tags')
                response.raise_for_status()
                models = [m['name'] for m in response.json()['models'] if isinstance(m.get('name'), str)]
            return dict(provider='ollama', connected=True, ready=self.model in models,
                        model=self.model, models=models,
                        message='' if self.model in models else '默认模型未安装，请检查本地 Ollama。')
        except (httpx.HTTPError, ValueError, KeyError, TypeError):
            return dict(provider='ollama', connected=False, ready=False, model=self.model,
                        models=[], message='无法连接本地 Ollama，请检查本地模型服务。')

    def ask(self, question, environment=None, model=''):
        model = model or self.model
        status = self.status()
        if not status['connected']:
            raise AssistantUnavailable(status['message'])
        if model not in status['models']:
            raise AssistantUnavailable('所选本地模型未安装，请刷新后重试。')
        if not local_ai.lock.acquire(blocking=False):
            raise AssistantUnavailable('本地模型正在回答另一条问题，请稍后重试。')
        started = time.monotonic()
        try:
            payload = dict(
                model=model, stream=False, think=False,
                options=dict(temperature=0.3, num_ctx=8192, num_predict=500),
                messages=[
                    dict(role='system', content=SYSTEM),
                    dict(role='user', content=json.dumps(
                        dict(question=question, environment=environment), ensure_ascii=False)),
                ],
            )
            with httpx.Client(timeout=httpx.Timeout(300, connect=5), trust_env=False) as client:
                response = client.post(self.base_url + '/api/chat', json=payload)
                response.raise_for_status()
                data = response.json()
            if data.get('done_reason') == 'length':
                raise AssistantUnavailable('本地模型回答超出长度限制，请缩短问题后重试。')
            answer = (data.get('message') or {}).get('content', '').strip()
            if not answer:
                raise AssistantUnavailable('本地模型没有返回内容，请重试。')
            return dict(answer=answer, provider='ollama', model=model,
                        elapsed_seconds=round(time.monotonic() - started, 2),
                        notice='本地模型直接生成（未引用知识库资料），仅供参考，不能替代实测数据与专家结论。')
        except httpx.TimeoutException as exc:
            raise AssistantUnavailable('本地模型响应超时，请稍后重试。') from exc
        except (httpx.HTTPError, ValueError, KeyError, TypeError) as exc:
            raise AssistantUnavailable('本地模型调用失败，请稍后重试；未使用模拟答案。') from exc
        finally:
            local_ai.lock.release()


assistant = Assistant()
