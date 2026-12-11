"""Run this node on its own (with the registry stub so registration can be tested).

    ros2 launch occupancy_node occupancy_manager.launch.py
    ros2 launch occupancy_node occupancy_manager.launch.py with_registry:=false
"""
import os

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.conditions import IfCondition
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def generate_launch_description():
    config = os.path.join(
        get_package_share_directory('occupancy_node'), 'config', 'occupancy_manager.yaml')
    return LaunchDescription([
        DeclareLaunchArgument(
            'with_registry', default_value='true',
            description='Also start the development registry stub (/system/register)'),
        Node(
            package='occupancy_node',
            executable='occupancy_manager',
            name='occupancy_manager',
            parameters=[config],
            output='screen',
            emulate_tty=True,
        ),
        Node(
            package='smart_city_common',
            executable='registry_stub',
            name='registry_stub',
            output='screen',
            emulate_tty=True,
            condition=IfCondition(LaunchConfiguration('with_registry')),
        ),
    ])
