"""Explicit, idempotent import of traceable project documentation, never demo seeds.

Run: python -m backend.import_project_knowledge --root /path/to/project
Existing IDs are preserved, including edits made through the knowledge editor.
"""
import argparse
from hashlib import sha256
from pathlib import Path

from .knowledge_graph import kg
from .store import now


SOURCES = [
    ('MQTT-TOPICS', 'docs/mqtt-protocol.md', '## 主题',
     'MQTT 主题与消息方向', 'MQTT 主题配置', '收发方向或 QoS 与固件要求不一致',
     '按资料核对 set、result、state、telemetry、availability 五个主题与 QoS 0',
     ['MQTT', '主题', 'QoS', '订阅', '发布'], []),
    ('MQTT-PROTOCOL', 'docs/mqtt-protocol.md', '## 消息适配',
     'r19 遥测、控制回执与设备 AI 模式', '遥测与控制协议核对', '协议字段、命令能力与状态确认有不同职责',
     '核对原始遥测、request_id、result 与 state；不把回执当作物理动作的独立确认',
     ['CMD', '命令', '雾化泵', '水位', '液位', 'EC', '遥测', '回执', 'AI模式'], ['EC', '液位']),
    ('MQTT-CONNECTION', 'docs/mqtt-protocol.md', '## 本机连接',
     'Docker 后端与本机 EMQX 连接', 'MQTT 连接配置', 'MQTT 地址、端口与 Client ID 需要符合现场配置',
     '核对后端与硬件是否到达同一本机 Broker，避免 Client ID 冲突',
     ['EMQX', 'Docker', '连接', 'Client ID', 'Broker'], []),
    ('MQTT-NETWORK', 'docs/local-emqx.md', '## 验证边界',
     '硬件网络与在线状态核对', '设备没有上报数据', '平台连接成功并不证明硬件已经联网并发送遥测',
     '核对 NANANA 网络、服务器实际地址与真实 telemetry、state',
     ['NANANA', '网络', '离线', '在线', '没有数据', '上报'], []),
    ('MQTT-VERIFY', 'docs/mqtt-protocol.md', '## 验证范围',
     'MQTT 联调验证范围与边界', '把平台连接成功当成硬件已经在工作', '连接成功、收到遥测与设备真正执行是不同层级，验证边界容易混淆',
     '核对真实 telemetry、result 回执与 state；验证环境不发布模拟遥测或冒充硬件',
     ['MQTT', '验证', '遥测', '回执', '边界'], []),
    ('CAMERA-PUSH', 'docs/camera.md', '## ESP32-P4 推送到电脑',
     'ESP32-P4 照片推送与接收服务', '远程摄像头提示接收服务已运行但尚未收到照片', '设备端没有把照片 POST 到本机接收服务，或电脑地址与网络不一致',
     '核对设备上传地址（电脑IP:500/snapshot）、端口 500 与同一局域网，约 20 秒推送一次',
     ['摄像头', 'ESP32-P4', '照片', '推送', '接收'], []),
    ('CAMERA-READ', 'docs/camera.md', '## 页面读取与原有摄像头兼容',
     '远程摄像头页面取图与兼容', '远程摄像头页面取不到画面', '摄像头服务路径与平台接收服务路径混用，或地址不可达',
     '按页面检测结果填写直接返回图片的地址，并区分设备摄像头服务与本机接收服务',
     ['摄像头', '页面', '地址', '兼容'], []),
    ('NEO4J-DATA', 'docs/neo4j.md', '## 数据与查询',
     'Neo4j 图谱数据与 Cypher 查询', '知识图谱查不到资料或关系', 'Neo4j 不可用或资料未写入图谱；业务库快照不能替代图谱查询',
     '检查 neo4j 容器与 /api/knowledge/status，资料经编辑页写入 Neo4j；离线时接口返回 503',
     ['Neo4j', '图谱', 'Cypher', '查询', '资料'], []),
    ('DEPLOY-OPS', 'docs/project-structure.md', '## 5. 部署与运维',
     '本机 Docker 部署与运维', '重建后端后页面提示服务暂不可用', 'nginx 缓存了旧 api 容器地址，或数据卷没有持久化',
     '重建 api 后重启 web；业务数据在 data/app、图谱在 data/neo4j，容器重建不会丢失',
     ['Docker', '部署', '运维', '数据卷', 'nginx'], []),
]


def import_sources(root):
    kg.initialize()
    existing = {k['id'] for k in kg.all()}
    added = []
    for key, relative, heading, title, problem, cause, measure, tags, environments in SOURCES:
        source_id = 'KB-PROJECT-' + key
        if source_id in existing:
            continue
        raw = (root / relative).read_bytes()
        text = raw.decode('utf-8-sig')
        start = text.index(heading)
        level = len(heading) - len(heading.lstrip('#'))
        end = text.find('\n' + '#' * level + ' ', start + len(heading))
        excerpt = text[start:end if end >= 0 else len(text)].strip()
        kg.upsert(dict(id=source_id, title=title, crop='番茄', problem=problem,
                       cause=cause, measure=measure, tags=tags, environments=environments,
                       content=excerpt, source=f'项目资料 · {relative} · {heading[3:]}（待核验）',
                       source_path=relative, source_sha256=sha256(raw).hexdigest(),
                       source_kind='project_document', verified=False,
                       created_at=now(), owner='teacher'))
        added.append(source_id)
    return added


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1])
    args = parser.parse_args()
    print({'imported': import_sources(args.root), 'status': kg.status()})
